"""Off-screen QA in Lvl_TestArena. Run with -ExecCmds="py <this file>" and -GaugeWidth=1920."""
import os
import re
import unreal

args = unreal.SystemLibrary.get_command_line()
width = int(re.search(r"GaugeWidth=(\d+)", args).group(1))
height = 720 if width == 1280 else 1080
out = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../../../production/qa/evidence/pressure-gauge"))
os.makedirs(out, exist_ok=True)
elapsed = 0.0
steps = [(5.0, "ListTextures")]
phase = 0.0
if "GaugeDanger" in args:
    steps.extend([(.5, "PressureDamage 259"), (2.1, "below-75"),
                  (.6, "PressureDamage 3.5"), (1.25, "pulse-75-high"), (.12, "pulse-75-low"),
                  (.7, "PressureDamage 70"), (1.0, "pulse-95-high"), (.12, "pulse-95-low"),
                  (.65, "PressureDamage 350"), (.055, "halfway"), (.7, "burst"),
                  (3.8, "respawn"), (.5, "set PressurePlayerState SCombos 5"),
                  (.5, "PressureDamage 350"), (.7, "choice"), (1.0, "quit")])
elif "GaugeWall" in args:
    steps.extend([(.5, "r.ExposureOffset 4"), (.3, "turn"), (.5, "PressureDamage 332.5"), (1.4, "pulse-95-wall"),
                  (1.0, "quit")])
elif width == 1920:
    if "GaugeBurstOnly" not in args:
        steps.append((.5, "00"))
        previous = 0
        for pressure in (10, 20, 25, 30, 40, 50, 60, 70, 75, 80, 90):
            steps.extend([(.55, "PressureDamage %g" % ((pressure - previous) * 3.5)), (1.6, str(pressure))])
            previous = pressure
        steps.extend([(1.1, "slomo 0.15"), (.1, "draining-1"),
                      (.1, "draining-2"), (.1, "draining-3"),
                      (.8, "slomo 1"), (.6, "draining")])
    steps.extend([(.5, "PressureDamage 35"), (1.95, "PressureDamage 350"),
                  (.055, "halfway"), (.5, "burst"), (4.2, "respawn"),
                  (.5, "set PressurePlayerState SCombos 5"), (.5, "PressureDamage 350"),
                  (.65, "choice"), (1.0, "quit")])
else:
    if width == 1280:
        steps.extend([(.5, "PressureDamage 262.5"), (2.5, "75-720p")])
    steps.extend([(.5, "PressureDamage 350"), (.65, "burst-%d" % width), (1.0, "quit")])


def tick(dt):
    global elapsed, phase
    elapsed += dt
    if not steps:
        return
    for world in unreal.ObjectIterator(unreal.World):
        if world.get_name() != "Lvl_TestArena":
            continue
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        if not pc:
            continue
        pawn = pc.get_controlled_pawn()
        pressure = pawn.get_pressure() if pawn else 0
        phase = (phase + dt * (1.0 + .024 * (pressure - 75))) % 1 if 75 <= pressure < 100 else 0
        if elapsed < steps[0][0]:
            return
        # Follow the beat without pausing it or forcing a HUD value.
        if steps[0][1].startswith("pulse-") and elapsed < 2.6:
            peak = 0 if steps[0][1].endswith("low") else .5
            if abs((phase - peak + .5) % 1 - .5) > .035:
                return
        threshold = {"draining-1": 89, "draining-2": 85, "draining-3": 81}.get(steps[0][1])
        if threshold and pawn and pawn.get_pressure() > threshold and elapsed < 12.0:
            return
        elapsed = 0.0
        command = steps.pop(0)[1]
        unreal.log("GAUGEQA {} pressure {} phase {:.3f}".format(command, pressure, phase))
        if command == "turn":
            pc.set_control_rotation(unreal.Rotator(pitch=20, yaw=81, roll=0))
            return
        if not command.startswith(("PressureDamage", "r.ExposureOffset", "ListTextures", "quit", "slomo", "set ")):
            dest = os.path.join(out, "gauge-" + command + ".png").replace("\\", "/")
            command = ("Shot -nosuffix filename=" + dest if command == "halfway" or command.startswith("pulse-") else
                       "HighResShot {}x{} filename={}".format(width, height, dest))
        unreal.SystemLibrary.execute_console_command(world, command, pc)
        return


unreal.register_slate_post_tick_callback(tick)
unreal.log("GAUGEQA ready")
