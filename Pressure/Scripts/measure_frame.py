"""Compare frame times between settings in Lvl_TestArena, inside one run of the game.

UnrealEditor.exe Pressure.uproject -game -RenderOffscreen -ResX=1920 -ResY=1080 -ForceRes -windowed
  -nosound -unattended -nosplash -nop4 -csvGpuStats "-ExecCmds=py <full path to this file>"
  "-Cases=base|no_gi:r.Lumen.DiffuseIndirect.Allow 0|high:scalability 2" [-Percent=100]

Each case is "name:console command;console command". Every case is captured twice, the second time in
reverse order, so warm-up and other programs show up as a difference between its two rows. After BOOT
and before the first case, the pawn is teleported to the first PlayerStart sorted by (y, x) and the
control rotation is set to match it so runs are comparable despite random spawn selection. Console
variables go back to the value they had; "scalability N" goes back to 3 (Epic). The level is not saved.
Then: python Pressure/Scripts/read_csv_profile.py
"""
import json
import os
import re
import unreal

args = unreal.SystemLibrary.get_command_line()


def arg(name, default):
    found = re.search(r'-%s="?([^"]*?)(?:"|\s-|$)' % name, args)
    return found.group(1).strip() if found else default


cases = []
for text in arg("Cases", "base").split("|"):
    name, _, commands = text.partition(":")
    cases.append((name.strip(), [c.strip() for c in commands.split(";") if c.strip()]))
order = cases + cases[::-1]
setup = ["r.VSync 0", "t.MaxFPS 0", "r.ScreenPercentage " + arg("Percent", "100")]
BOOT, SETTLE, CAPTURE, COOL = 12.0, 4.0, 8.0, 2.0
names_file = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Profiling", "measure_frame.json")
state = {"i": -1, "t": 0.0, "phase": "boot", "undo": []}


def undo_for(command):
    words = command.split()
    if words[0].lower() == "scalability":
        return "scalability 3"
    return "{} {}".format(words[0], unreal.SystemLibrary.get_console_variable_string_value(words[0]))


def tick(dt):
    for world in unreal.ObjectIterator(unreal.World):
        if world.get_name() == "Lvl_TestArena":
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            if pc and pc.get_controlled_pawn():
                break
    else:
        return

    def run(command):
        unreal.SystemLibrary.execute_console_command(world, command, pc)

    state["t"] += dt
    phase, t = state["phase"], state["t"]
    if phase == "boot" and t >= BOOT:
        for command in setup:
            run(command)
        # The arena picks a random PlayerStart per run; pin to the first by (y, x) so rows compare fairly.
        starts = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
        starts = sorted(starts, key=lambda s: (s.get_actor_location().y, s.get_actor_location().x))
        if starts:
            start = starts[0]
            loc = start.get_actor_location()
            rot = start.get_actor_rotation()
            pc.get_controlled_pawn().set_actor_location(loc, False, True)  # sweep=False, teleport=True
            pc.set_control_rotation(rot)
            unreal.log("MEASURE start: {} at ({:.1f}, {:.1f}, {:.1f}) rot ({:.1f}, {:.1f}, {:.1f})".format(
                start.get_name(), loc.x, loc.y, loc.z, rot.pitch, rot.yaw, rot.roll))
        else:
            unreal.log_warning("MEASURE: no PlayerStart found")
        state.update(phase="next")
    elif phase == "next":
        state["i"] += 1
        if state["i"] >= len(order):
            os.makedirs(os.path.dirname(names_file), exist_ok=True)
            with open(names_file, "w") as out:
                json.dump([name for name, _ in order], out)
            run("quit")
            state["phase"] = "done"
            return
        commands = order[state["i"]][1]
        state["undo"] = [undo_for(c) for c in commands]
        for command in commands:
            run(command)
        state.update(phase="settle", t=0.0)
    elif phase == "settle" and t >= SETTLE:
        run("csvprofile start")
        state.update(phase="capture", t=0.0)
    elif phase == "capture" and t >= CAPTURE:
        run("csvprofile stop")
        for command in state["undo"]:
            run(command)
        state.update(phase="cool", t=0.0)
    elif phase == "cool" and t >= COOL:
        state["phase"] = "next"


unreal.register_slate_post_tick_callback(tick)
unreal.log("MEASURE ready: " + ", ".join(name for name, _ in order))
