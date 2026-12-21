"""Generate /Game/Maps/Lvl_Proto_Roundhouse with the Unreal Python commandlet."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from level_kit import Arena, STEP, build


def layout():
    a = Arena("Roundhouse", 48, 48, 11)
    for s in (-1, 1):
        a.box(s*19, 0, 0, 10, 16, 4)
        a.box(0, s*19, 0, 16, 10, 4)
        a.pad((s*5, 0, 0), (s*18.5, 0, 4))
        a.pad((0, s*5, 0), (0, s*18.5, 4))
        a.bar(s*7, s*5, 0)
        a.bar(-s*5, s*7, 0, 90)
        for t in (-1, 1):
            a.box(s*16, t*16, 0, 16, 16, STEP)
            a.box(s*20, t*20, 0, 14, 1, 11, "wall", -s*t*45)
            a.box(s*20, t*20, 11, 14, 1, 54, "bound", -s*t*45)
            a.column(s*10.5, t*10.5, STEP, 3.6, 6)
            if s == t:
                a.start(s*13.5, t*19.5, STEP, -90*t)
                a.box(s*18, t*11, STEP, 5, 6, 4-STEP, "deck", 0 if t>0 else 180, "Ramp")
                a.box(s*16, -t*5, 4, 2, 3, STEP, "cover")
            else:
                a.start(s*19.5, t*13.5, STEP, 90+90*s)
                a.box(s*11, t*18, STEP, 5, 6, 4-STEP, "deck", -90 if s>0 else 90, "Ramp")
                a.box(-s*5, t*16, 4, 3, 2, STEP, "cover")
    a.column(0, 0, 0, 4.5, STEP)
    a.mark(0, 0, STEP)
    a.routes = [[(18,0),(18,12),(14,16),(0,18),(-12,18),(-18,12),(-18,0),
                 (-18,-12),(-14,-16),(0,-18),(12,-18),(18,-12),(18,0)]]
    a.views = {"player_pit": (-11,-4,0, 12,7), "player_gallery": (15,3,4, -161,-16),
               "overview": (-37,-26,59, 35,-51)}
    return a


if __name__ == "__main__":
    build(layout())
