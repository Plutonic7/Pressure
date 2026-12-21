"""Generate /Game/Maps/Lvl_Proto_Stitch with the Unreal Python commandlet."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from level_kit import Arena, STEP, build


def layout():
    a = Arena("Stitch", 68, 36, 11)
    # The open stretch between the two waist walls is both bridge and tunnel.
    a.box(0, 0, 2.9, 22, 6, .6)
    a.mark(0, 0, 3.5)
    for s in (-1, 1):
        a.box(0, s*7.5, 0, 7, 9, 8.5, "cover")
        a.box(0, s*2.98, .35, 7, .04, .08, "rail")
        a.box(0, s*2.98, 2.68, 7, .04, .08, "rail")
        a.box(0, s*12.75, 0, 7, 1.5, STEP)
        a.box(s*14.5, 0, 2.9, 7, 20, .6)
        a.box(s*9, s*2, 3.5, 2, 1.5, STEP, "cover")
        a.bar(s*9, -s*6, 0)
        a.anchor(s*14, 0, 8, (s*24, 0, 0))
        a.box(s*24, 0, 0, 3, 4, 5.5, "cover")
        for t in (-1, 1):
            a.pad((s*28,t*6,0), (s*14.5,t*6,3.5))
            a.box(s*14.5, t*9, 0, 6, 2, 2.9, "cover")
            a.box(s*22, t*12.5, 0, 3, 4, 3, "cover")
            a.start(s*29, t*13, 0, -90*t-s*t*45)
            a.box(s*8, t*14, 0, 3, 3, STEP)
    a.routes = [[(-31,0),(-31,12),(-24,16.5),(24,16.5),(31,12),(31,0),
                 (31,-12),(24,-16.5),(-24,-16.5),(-31,-12),(-31,0)],
                [(-20,0), (20,0)]]
    a.views = {"player_court": (32,-7,0, 161,3), "player_bridge": (-13,1,3.5, -5,-5),
               "player_tunnel": (-9,-1,0, 6,0), "overview": (0,-34,47,90,-51)}
    return a


if __name__ == "__main__":
    build(layout())
