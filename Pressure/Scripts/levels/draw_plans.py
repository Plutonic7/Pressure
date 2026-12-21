"""Run with desktop Python and Pillow. Plan axis convention matches a camera looking down +X right."""
from math import cos, sin, radians, dist
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import build_level_roundhouse
import build_level_stitch
import build_level_switchback

ROOT = Path(__file__).resolve().parents[2] / "Saved" / "LevelProtos"
BG, WHITE, MUTED = "#101823", "#f3f8ff", "#a5b9cc"
FLOOR, MID, HIGH, TOP, COVER = "#293c50", "#40586e", "#607c96", "#849eb6", "#182737"
PAD, BAR, PRIZE, PATH = "#ff9c44", "#55e8ff", "#ff68a7", "#cfe4ed"


def draw(a, number, idea, hints):
    img = Image.new("RGB", (1800, 1280), BG)
    d = ImageDraw.Draw(img)
    scale = min(1180/a.w, 974/a.d)

    def p(x,y,*_):
        return (669+scale*x, 682+scale*y)

    def label(x,y,s,size=24,ink=WHITE,bold=False,anchor="lm"):
        font = ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf",size)
        d.text((x,y),s,fill=ink,font=font,anchor=anchor)

    def line(points,ink,width):
        d.line(points,fill=ink,width=width,joint="curve")

    def disc(x,y,r,ink,edge=BG):
        d.ellipse((x-r,y-r,x+r,y+r),ink,edge,3)

    def diamond(x,y,ink):
        d.polygon([(x,y-15),(x+15,y),(x,y+15),(x-15,y)],ink,BG,3)

    def arrow(start,end):
        x,y = start
        dx,dy = [(v-u)/dist(start,end) for u,v in zip(start,end)]
        r,t = end
        line([start,end], BG, 11)
        line([start,end], PAD, 5)
        disc(x,y,15,PAD)
        disc(x,y,6,BG)
        disc(r,t,18,BG,PAD)
        d.polygon([(r+dx*11,t+dy*11),(r-dx*7-dy*9,t-dy*7+dx*9),(r-dx*7+dy*9,t-dy*7-dx*9)],PAD)

    label(60,50,f"PRESSURE    /    ARENA STUDIES                                      0{number}   /   03",22,PAD,True)
    label(56,110,a.name,62,WHITE,True)
    label(1260,111,idea,30,MUTED,False,"rm")
    line([(60,161),(1740,161)],"#395065",2)
    line([(1305,195),(1305,1210)],"#395065",2)

    for x,y,z,w,h,r,key,yaw,shape in sorted(a.parts,key=lambda v:v[2]+v[5]):
        if key not in ("wall","deck","floor","cover"):
            continue
        color = {"floor":FLOOR,"wall":BG,"cover":COVER}.get(key, MID if z+r<=1.5 else HIGH if z+r<=4 else TOP)
        c,s = cos(radians(yaw)), sin(radians(yaw))

        def pt(i,j):
            return p(x+i*w*c-j*h*s,y+i*w*s+j*h*c)

        if shape == "Cylinder":
            d.ellipse([pt(-.5,-.5),pt(.5,.5)],color,BG,3)
        else:
            corners = [pt(-.5,-.5),pt(.5,-.5),pt(.5,.5),pt(-.5,.5)]
            d.polygon(corners,color,BG,3)
            if shape == "Ramp":
                for i in range(-3,4):
                    line([pt(-.45,i/8),pt(.45,i/8)],FLOOR,3)
    # Hide the inaccessible wedges beyond Roundhouse's chamfers.
    if number == 1:
        for i in (-1,1):
            for j in (-1,1):
                d.polygon([p(i*x,j*y) for x,y in [(15.3,24),(24,15.3),(24,24)]],BG)
    for route in a.routes:
        for start,end in zip(route,route[1:]):
            u,v = p(*start),p(*end)
            n = max(1,round(dist(u,v)/20))
            for k in range(n):
                line([tuple(x+(y-x)*t/n for x,y in zip(u,v)) for t in (k,k+.52)],PATH,4)
    for src,dst,_ in a.pads:
        arrow(p(*src),p(*dst))
    for x,y,z,yaw in a.bars:
        pts = [p(x-i*sin(radians(yaw)),y+i*cos(radians(yaw))) for i in (-2,2)]
        line(pts,BG,14)
        line(pts,BAR,7)
        for pt in pts:
            disc(*pt,8,BAR)
    for i,loc in enumerate(a.starts):
        x,y = p(*loc)
        disc(x,y,20,WHITE)
        label(x,y-2,str(i+1),24,BG,True,"mm")
    for loc in a.anchors:
        diamond(*p(*loc),BAR)
    for loc in a.marks:
        diamond(*p(*loc),PRIZE)

    length = 10*scale
    line([(65,1220),(65+length,1220)],WHITE,6)
    for i in (0,.5,1):
        line([(65+i*length,1208),(65+i*length,1228)],WHITE,4)
    label(83+length,1218,"10 m",23)
    label(1260,1220,"+X  →       +Y  ↓",23,MUTED,True,"rm")

    label(1350,210,f"{a.w} × {a.d} m",42,WHITE,True)
    label(1350,270,f"{len(a.pads)} pads    /    4 starts",27,MUTED)
    label(1350,362,"ROUTES",22,PAD,True)
    arrow((1367,425),(1432,425))
    line([(1356,482),(1440,482)],BAR,7)
    for x in (1356,1440):
        disc(x,482,8,BAR)
    diamond(1399,539,BAR)
    diamond(1399,596,PRIZE)
    disc(1399,653,18,WHITE)
    label(1399,652,"1",22,BG,True,"mm")
    for x in range(1356,1440,22):
        line([(x,710),(x+12,710)],PATH,4)
    for i,s in enumerate(["Pad to landing","Monkey bar","Grapple target","Pickup marker","Player start","Suggested path"]):
        label(1470,425+i*57,s,25)
    label(1350,810,"ELEVATION",22,PAD,True)
    levels = [(FLOOR,"Floor"),(MID,"1.5 m"),(HIGH,"4 m" if number==1 else "3.5 m")]
    if number==3:
        levels.append((TOP,"7 m"))
    levels.append((COVER,"Cover"))
    for i,(color,txt) in enumerate(levels):
        x,y = 1350+185*(i%2),866+46*(i//2)
        d.rectangle((x,y-14,x+38,y+14),color,"#7991a5")
        label(x+52,y,txt,23)
    label(1350,1050,"TRY THIS",22,PAD,True)
    for i,s in enumerate(hints):
        label(1350,1100+i*37,s,25)
    (ROOT/a.name).mkdir(parents=True, exist_ok=True)
    img.save(ROOT/a.name/"plan.png")


if __name__ == "__main__":
    draw(build_level_roundhouse.layout(),1,"Four exits from the bowl",
         ["Ride a pad to the gallery,", "take the ramp down and", "cut back through the bars."])
    draw(build_level_stitch.layout(),2,"Two courts, one contested bridge",
         ["Cross under the bridge,", "then launch onto the far", "wing to attack from above."])
    draw(build_level_switchback.layout(),3,"Two launches to the crown",
         ["Chain the orange pads,", "dash the 8 m gap and drop", "back into the lower loop."])
