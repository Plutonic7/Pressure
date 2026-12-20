"""Off-screen look at the combo meter in Lvl_TestArena.

Run the game with -RenderOffscreen -benchmark -fps=100 (so each frame is 10 ms, however long it takes to draw),
-ExecCmds="py <this file>", -ResX/-ResY and -ComboOut=<folder>. Stops on every rank, then steps through A to S,
SS to SSS and S to A in 20 ms steps. -ComboOnly=ranks skips the steps.
"""
import os
import re
import unreal

args = unreal.SystemLibrary.get_command_line()
out = re.search(r"-ComboOut=(\S+)", args).group(1)
only = re.search(r"-ComboOnly=(\S+)", args)
os.makedirs(out, exist_ok=True)
steps = [(5.0, None)]
for rank in range(1, 7):
    steps += [(.3, "PressureRank %d" % rank), (1.1, "shot rank%d" % rank)]
if not only:
    for low, high in ((3, 4), (5, 6), (4, 3)):
        steps += [(.2, "PressureRank %d" % low), (1.0, "PressureRank %d" % high)]
        steps += [(.02, "shot step%d%d-%02d" % (low, high, i)) for i in range(24)]
    steps += [(.2, "PressureRank 1"), (6.0, "shot over")]
steps.append((1.0, "quit"))
elapsed = 0.0


def tick(dt):
    global elapsed
    elapsed += dt
    if not steps or elapsed < steps[0][0]:
        return
    for world in unreal.ObjectIterator(unreal.World):
        pc = unreal.GameplayStatics.get_player_controller(world, 0) if world.get_name() == "Lvl_TestArena" else None
        if not pc:
            continue
        elapsed = 0.0
        command = steps.pop(0)[1]
        if command and command.startswith("shot "):
            command = "Shot -nosuffix showui filename=" + os.path.join(out, command[5:] + ".png").replace("\\", "/")
        if command:
            unreal.log("COMBOQA " + command)
            unreal.SystemLibrary.execute_console_command(world, command, pc)
        return


unreal.register_slate_post_tick_callback(tick)
