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
if "GaugeBurstOnly" in args and width == 1920:
    steps.extend([(.5, "PressureDamage 315"), (1.9, "PressureDamage 35"),
                  (.145, "halfway"), (.5, "burst"), (1.0, "quit")])
elif width == 1920:
    steps.append((1.0, "00"))
    last = 0
    for value in (10, 20, 25, 30, 40, 50, 60, 70, 75, 80, 90):
        steps.append((.55, "PressureDamage %g" % ((value - last) * 3.5)))
        steps.append((1.65, "%02d" % value))
        last = value
    steps.extend([(3.1, "draining"), (.65, "PressureDamage 350"), (.42, "burst"),
                  (5.5, "respawn"), (1.0, "quit")])
elif width == 1280:
    steps.extend([(.5, "PressureDamage 262.5"), (3.0, "75-720p"), (1.0, "quit")])
else:
    steps.extend([(.5, "PressureDamage 350"), (.43, "burst-%d" % width), (1.0, "quit")])


def tick(dt):
    global elapsed
    elapsed += dt
    if not steps or elapsed < steps[0][0]:
        return
    for world in unreal.ObjectIterator(unreal.World):
        if world.get_name() != "Lvl_TestArena":
            continue
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        if not pc:
            continue
        elapsed = 0.0
        command = steps.pop(0)[1]
        pawn = pc.get_controlled_pawn()
        unreal.log("GAUGEQA {} pressure {}".format(command, pawn.get_pressure() if pawn else "no pawn"))
        if not command.startswith(("PressureDamage", "ListTextures", "quit")):
            dest = os.path.join(out, "gauge-" + command + ".png").replace("\\", "/")
            command = ("Shot filename=" + dest if command == "halfway" else
                       "HighResShot {}x{} filename={}".format(width, height, dest))
        unreal.SystemLibrary.execute_console_command(world, command, pc)
        return


unreal.register_slate_post_tick_callback(tick)
unreal.log("GAUGEQA ready")
