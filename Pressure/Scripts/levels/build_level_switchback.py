"""Generate /Game/Maps/Lvl_Proto_Switchback with the Unreal Python commandlet."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from level_kit import Arena, DASH_GAP, STEP, build


def layout():
    a = Arena("Switchback", 42, 42, 14)
    # Two orthogonal pairs of shelves leave a continuous floor below.
    for s in (-1, 1):
        a.box(s*16, 0, 2.9, 10, 22, .6)
        a.box(0, s*16, 6.4, 20, 10, .6)
        a.box(0, s*18, 0, 4, 3, 6.4, "cover")
        a.box(s*19, 0, 0, 4, 4, 2.9, "cover")
        a.bar(s*7, 0, 0)
        a.anchor(-s*3.5, s*9, 10, (-s*5, s*4, 0))
        a.box(s*4, s*14, 7, 2, 3, STEP, "cover")
        for t in (-1, 1):
            a.pad((s*2,t*7,0), (s*16,t*7,3.5))
            a.pad((s*13,t*3,3.5), (s*7,t*16,7))
            a.start(s*18,t*16,0, -90*t)
            a.column(s*12.5,t*12.5,0,3.6,5.5)
            a.box(s*6,t*14,0,3,3,STEP)
    # The 8 m gap beats a walking jump but fits a 12 m/s dash jump.
    assert 8 < DASH_GAP
    a.box(0,0,6.4,6,6,.6)
    a.column(0,0,0,3,STEP)
    a.mark(0,0,7)
    a.routes = [[(0,-15),(0,15)], [(-15,-9),(-15,9),(0,10),(15,9),(15,-9),(0,-10),(-15,-9)]]
    a.views = {"player_floor": (-9,-10,0, 34,17), "player_wing": (18,-6,3.5, 147,10),
               "player_high": (-3,18,7, -79,-18), "overview": (-32,-31,54,44,-50)}
    return a


if __name__ == "__main__":
    build(layout())
