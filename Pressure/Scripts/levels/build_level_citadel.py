"""Build Lvl_Proto_Citadel with -run=pythonscript -script=<absolute path> -nullrhi."""
import os
import sys
from math import sin, cos, radians

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from citadel_geometry import Masonry
from level_kit import build


def foundations(a):
    # Outer ground, stepped pit and a service channel opening in the machine court.
    for s in (-1,1):
        a.box(s*42,0,-9,52,112,9,"floor")
        a.box(s*11,29,-9,10,30,9,"floor")
        a.box(s*12.5,0,-8,7,28,4,"wall")
    a.box(0,-35,-9,32,42,9,"floor")
    a.box(0,50,-9,32,12,9,"floor")
    a.box(0,15,-9,18,58,1,"floor")
    a.slab(0,22.5,0,12,17,"floor",1.4)
    for s in (-1,1):
        a.box(s*5.5,22.5,-8,1,17,6.6,"iron")
        a.box(s*4.93,22.5,-6, .1,17,.12,"brass")
        a.box(s*4.5,37.5,-8,3,13,4,"wall")
    a.box(0,41,-8,6,6,4,"wall")
    a.pad((0,27,-8),(-2,41,-4))
    a.pad((3,39,-4),(3,50,0))
    # Boundary towers and sloped counterforts give the perimeter a varied skyline.
    for s in (-1,1):
        for i,x in enumerate(range(-60,61,15)):
            h = (16,20,14,17)[i%4]
            a.box(x,s*55,0,4,2,h,"cover")
            a.box(x,s*55,h,5,2.6,.7,"rim")
            a.box(x,s*53,0,2.5,2,7,"wall",0 if s<0 else 180,"Ramp")
            for j in (-1,1):
                a.box(x+j*1.3,s*53.96,8,.12,.1,h-9,"brass")
        for y in range(-48,49,12):
            a.box(s*67,y,0,2,4,17,"cover")
            a.box(s*65,y,0,2,2,7,"wall",90*s,"Ramp")
            a.box(s*67,y,17,2.6,5,.65,"rim")
        for j in range(-18,19):
            a.box(j*3.6,s*55.6,13,1.65,.8,1.3,"wall")
        for j in range(-15,16):
            a.box(s*67.6,j*3.5,13,.8,1.65,1.3,"wall")


def wheel(a):
    # Twin bearing houses support a fractured 24 m diameter flywheel.
    for s in (-1,1):
        a.pier(s*7,0,-8,32,1.65)
        a.box(s*7,0,17,4.5,4.5,5,"iron",45)
        for t in (-1,1):
            a.box(s*7,t*1.65,-5,.34,.12,21,"brass")
        a.beam(s*3.5,0,22,8,2,1.3,0,s*20,"rim")
    for i in range(32):
        if i in (6,7,14,15,16,17,18,20):
            continue
        theta = radians(i*11.25)
        for r,thick,depth,key in [(11.6,1.45,2.5,"iron"),(10.65,.2,2.6,"brass"),
                                  (12.5,.85,3.1,"rim" if i%4==0 else "wall")]:
            a.beam(r*sin(theta),0,22+r*cos(theta),r*.196,depth,thick,0,-i*11.25,key)
        if i%4==0:
            a.beam(6*sin(theta),0,22+6*cos(theta),10,1.1,.85,0,90-i*11.25,"cover")
    a.beam(0,0,22,4,4,4,0,45,"cover")
    a.beam(0,0,22,2,4.2,2,0,45,"brass")
    a.box(0,0,-8,5,5,.05,"danger")
    for k in range(-2,3):
        a.box(k,0,-8,.34,5,.09,"iron")


def hall(a):
    wheel(a)
    for s in (-1,1):
        a.slab(s*24,0,4,8,34)
        a.slab(0,s*21,4,56,8)
        a.slab(0,s*15,8,7,22)
        a.box(0,s*4.1,8,7,.2,.07,"climb")
        a.pad((s*14,s*21,4),(0,s*21,8))
        a.anchor(s*5,s*12,11,(s*9,s*17,4))
        a.bar(-s*11,s*20,4,0)
        a.bar(s*24,-s*14,4,90)
        a.slab(s*34,0,4,12,6)
        # Release the second bar above the drop to land on a bearing balcony.
        a.chain(s*16.6,0,0,180 if s>0 else 0)
        a.slab(s*11,0,8,6,4)
        a.beam(s*10,0,5,8,1.1,.9,0,s*34,"wall")
        a.arch(s*32,0,0,12,9,90)
        a.arch(0,s*28,0,14,11)
        for t in (-1,1):
            a.pad((s*2,t*6,-8),(s*12.5,t*6,-4))
            a.pad((s*11,t*11,-4),(s*22,t*11,0))
            a.pier(s*18,t*15,0,13 if s==t else 8,1.5)
            a.pier(s*26,t*5,0,3.2,.85)
            a.pier(s*10,t*22,0,3.2,1)
            a.box(s*15,t*18,4,3,1.6,1.4,"cover",s*t*24)
            a.box(s*32,t*17,0,3,7,14 if s==t else 10,"wall")
            a.box(s*32,t*17,10 if s!=t else 14,4,8,.6,"rim")
            a.box(s*17,t*28,0,10,3,10,"cover")
            a.box(s*17,t*28,10,11,4,.65,"rim")
            a.box(s*14,t*26,0,2,2,7,"wall",180 if t>0 else 0,"Ramp")
            # Window across the eastern/western wall with over 7 m clear under its lintel.
            a.box(s*32,t*9.5,8,3,8,3,"wall")
            a.box(s*32,t*9.5,7.7,3.4,8,.3,"rim")
            if s==t:
                a.pad((s*38,t*9,0),(s*24,t*9,4))
            else:
                a.box(s*24,t*8,4,2.5,2,1.4,"cover",30)
            if s!=t:
                a.box(s*25,t*21,4,2.2,2.2,2.5,"cover",45)
    a.mark(0,-6,8)
    a.gaps.append(((0,-5,8),(0,5,8)))
    # Stepped climb from the basin to the north sill.
    for i in range(1,7):
        a.box(0,-7.5-i,-8,4,1,i*8/6,"deck")
        a.box(0,-7.06-i,-8+i*8/6,4,.1,.045,"climb")
    for s in (-1,1):
        a.stairs(s*24,33,0,-90)
        a.box(s*8.5,s*18.2,4,2,2,1.45,"cover",18)

def cloister(a):
    # The arcade is broken on the diagonal. Two opposing stair flights bypass the bars.
    a.slab(-48,0,4,16,7)
    a.slab(-59,0,4,6,45)
    for s in (-1,1):
        a.arch(-47,s*16,0,12,7)
        a.arch(-59,s*7,0,10,9)
        a.slab(-47,s*21,4,18,7)
        a.stairs(-30,s*21,0,180)
        a.slab(-48,s*11,8,7,14)
        a.box(-48,s*4.12,8,7,.24,.05,"climb")
        a.pad((-59,s*13,4),(-48,s*13,8))
        a.chain(-43,s*6,0,180)
        a.anchor(-51,s*6,10,(-58,s*3,4))
        for y in (4,12,20):
            a.pier(-60,s*y,0,3.2,.75)
        for i in range(3):
            a.box(-39-i*.45,s*(14+i*3),0,3,2.5,2+i*1.5,"wall",s*25)
        a.box(-54,s*12,0,2,4,2.5,"cover",-s*22)
    a.mark(-48,12,8)
    a.gaps.append(((-48,-5,8),(-48,5,8)))
    a.shaft(-48,27)
    a.ramp(-59,27.5,0,-90)
    a.bar(-36,-12,0,90)


def tower(a):
    # Seven staggered 4 m lifts. A floor repeats only after a full 16 m revolution.
    corners = [(41,-9),(59,-9),(59,9),(41,9)]
    for i in range(7):
        x,y = corners[i%4]
        xx,yy = corners[(i+1)%4]
        h = (i+1)*4
        a.pad((x+(xx-x)/4,y+(yy-y)/4,h-4),(xx,yy,h))
        # Extend the receiving shelf 6 m towards the next pad.
        q,r = corners[(i+2)%4]
        a.slab(xx+(q-xx)/12,yy+(r-yy)/12,h,11 if xx!=q else 8,11 if yy!=r else 8)
        a.box(xx+(xx-50)*.4,yy*1.4,h,1,1,1.2,"cover")
    a.mark(41,11,28)
    for s in (-1,1):
        for t in (-1,1):
            x,y = 50+s*9,t*9
            a.pier(50+s*14,t*14,0,28 if s!=t else 32,1.6)
            a.box(50+s*14,t*12.38,4,.23,.08,21,"brass")
            a.box(x,t*17,0,5,3,5,"cover",s*t*28)
            shelf = {(1,-1):4,(1,1):8,(-1,1):12,(-1,-1):16}[s,t]
            a.anchor(50+s*4,t*4,shelf+7,(x,y,shelf))
        a.arch(50,s*21,0,13,8)
        a.bar(50,s*15,0,90)
        a.box(50+s*5,4,0,2,3,3.2,"wall",s*22)
    a.slab(43,0,4,6,6)
    a.ramp(51,0,0,180,5)
    a.shaft(60,24)
    # Double crown and high cross-ties outside the launch lanes.
    for s in (-1,1):
        a.box(50,s*14,27,28,1.8,1,"wall")
        a.box(50+s*14,0,27,1.8,28,1,"wall")
        for t in (-1,1):
            a.beam(50+s*10,t*14,25,9,1.5,1,0,-s*32,"cover")


def terraces(a):
    # Elevated northern viaduct, interrupted by an eight metre dash.
    for s in (-1,1):
        a.slab(s*29,-41,4,50,7)
        a.box(s*4.12,-41,4,.24,7,.07,"climb")
        a.stairs(s*62,-41,0,180 if s>0 else 0)
        a.slab(s*26,-31.25,4,6,12.5)
        # Leave the stair mouth under the crossing open at the hall end.
        a.arch(s*27,-34,0,11,8)
        a.pad((s*14,-52,0),(s*14,-41,4))
        a.bar(s*22,-48,0)
        a.chain(s*6,-35,0,90)
        a.slab(s*8,-30,4,6,5)
        a.pier(s*13,-34,0,7)
        a.box(s*36,-47,0,5,3,4,"wall",s*30)
        a.box(s*47,-36,0,6,2,4,"cover",s*-18)
        a.box(s*31,-40,4,2,3,1.5,"wall")
        for x in (9,22,35,49):
            a.pier(s*x,-42,0,3.2,.88)
        for k in range(3):
            a.box(s*(38+k*4),-28,0,3.9,3,10-k*2,"wall",s*8)
        a.box(s*30,-31,0,2,4,6,"cover")
    a.slab(0,-30,8,7,8)
    a.mark(0,-32,8)
    a.gaps.append(((-5,-41,4),(5,-41,4)))


def machinery(a):
    for s in (-1,1):
        a.slab(s*23,41,4,30,7)
        a.slab(s*12,31.25,4,6,12.5)
        a.slab(s*34,31.25,4,6,12.5)
        a.slab(s*31,23,4,6,4)
        a.stairs(s*46,41,0,180 if s>0 else 0)
        a.pad((s*12,51,0),(s*12,41,4))
        a.pad((s*32,41,4),(s*19,41,8))
        a.slab(s*18,41,8,9,8)
        a.anchor(s*24,35,12,(s*19,41,8))
        a.box(s*26,48,0,5,3,3.5,"cover",s*25)
        a.bar(s*40,32,0)
        a.arch(s*49,36,0,14,7)
        a.box(s*50,43,0,4,8,5,"cover",s*18)
        a.box(s*35,29,0,7,3,3.2,"wall")
        a.box(s*52,25,0,4,7,7,"iron",s*24)
        # Bank of pressure vessels with banded shells, connected overhead.
        for i,(x,y) in enumerate([(11,34),(20,36),(31,35),(55,48),(60,35)]):
            h = (7,11,6,9,13)[i]
            a.column(s*x,y,0,4,h,"cover")
            for z in (.4,h-.9):
                a.column(s*x,y,z,4.45,.45,"iron")
                a.column(s*x,y,z+.45,4.32,.1,"brass")
            a.column(s*x,y,h,2.6,1.3,"wall")
        a.beam(s*16,35,9,10,1.6,1.6,11,20*s,"iron")
        for x in (11,28,36):
            a.pier(s*x,43,0,3.2,.8)
    a.slab(0,30,8,7,8)
    a.mark(19,41,8)

def starts(a):
    # Freestanding screens with two side exits. Give each pair a different approach.
    for x,y,z,yaw in [(-57,-49,0,0),(61,49,0,180),(-59,18,4,0),(59,-22,0,180),
                      (22,-41,4,90),(-25,41,4,-90),(-24,-21,4,0),(24,21,4,180)]:
        a.start(x,y,z,yaw)
        c,s = cos(radians(yaw)),sin(radians(yaw))
        offset = 5 if z==0 else (2 if x==-59 else 3)
        sy = y+offset*s-(1 if x==-59 else 0)
        a.box(x+offset*c,sy,z,1.2,5,4.5,"cover",yaw)
        a.box(x+offset*c,sy,z+4.5,1.6,5.4,.45,"rim",yaw)


def layout():
    a = Masonry()
    for step in (foundations, hall, cloister, tower, terraces, machinery, starts):
        step(a)
    # Unbroken ground lap, in walking order. Also used for the plan and capsule sweeps.
    a.lap = [(-23,0),(-48,0),(-50,-34),(-45,-32.75),(-37.5,-33.25),(-34,-37),
             (-11.5,-37),(-8,-33),(9,-32),(12,-31),(15,-31),(20,-37),(34,-37),
             (48,-30.75),(50,-29),(50,-12),(58,-3),(59,0),(53,18),(42,27),
             (37,35),(33,39.5),(18,39.5),(16,38),(10,38),(7.25,36),(7.5,31.5),
             (9.75,29.5),(9.75,26.5),(8.5,25.25),(-9,19.5),(-19.5,18.25),
             (-25,15),(-23,0)]
    a.views = {
        "player_wheel": (8,-22,4,108,18),
        "player_sump": (-4,-11,-8,64,15),
        "player_cloister": (-59,-18,4,58,5),
        "player_window": (42,9,0,178,8),
        "player_winding": (51,-17,0,94,36),
        "player_crown": (35.55,2,28,-166,-35),
        "player_works": (21,43.5,8,-143,0),
        "player_viaduct": (12,-40,4,167,4),
        "overview": (23,-102,129,103,-52)}
    return a


if __name__ == "__main__":
    build(layout())
