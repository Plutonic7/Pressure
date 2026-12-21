"""Draw the two height cuts and the tower inset directly from the build data with Pillow."""
from math import sin, cos, radians, dist
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from build_level_citadel import layout

OUT = Path(__file__).resolve().parents[2]/"Saved"/"LevelProtos"/"Citadel"
BG, DIM, INK, PAPER = "#101923","#95a9be","#080e16","#f5f9ff"
PAD, BAR, JUMP, PRIZE = "#ffa346","#52edff","#75f2a0","#ff73b4"
ELEV = {-8:"#324256",-4:"#455c6f",0:"#57738a",4:"#7797ae",8:"#a3c0ce"}
a = layout()


def sheet(upper):
    im = Image.new("RGB",(2160,1580),BG)
    d = ImageDraw.Draw(im)
    def label(x,y,txt,size=25,color=PAPER,bold=False,anchor="lm",edge=0):
        font = ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf",size)
        d.text((x,y),txt,font=font,fill=color,anchor=anchor,stroke_width=edge,stroke_fill=BG)

    def line(points,color,width=5):
        d.line(points,fill=color,width=width,joint="curve")

    def dot(p,r,c,edge=BG):
        d.ellipse((p[0]-r,p[1]-r,p[0]+r,p[1]+r),c,edge,3)

    def diamond(p,color):
        x,y = p
        d.polygon([(x-14,y),(x,y-14),(x+14,y),(x,y+14)],color,INK,3)

    def arrow(src,dst,color=PAD):
        x,y = dst
        dx,dy = [(v-u)/dist(src,dst) for u,v in zip(src,dst)]
        line([src,dst],INK,10)
        line([src,dst],color,5)
        dot(src,11,color)
        dot(src,4,INK)
        dot(dst,14,INK,color)
        d.polygon([(x+dx*9,y+dy*9),(x-dx*6-dy*7,y-dy*6+dx*7),(x-dx*6+dy*7,y-dy*6-dx*7)],color)

    def p(x,y,*_):
        return 841+x*11.5,830+y*11.5

    label(55,49,"PRESSURE     /     CITADEL                                     "+("02    HIGH ROUTES" if upper else "01    LOWER ROUTES"),24,PAD,True)
    label(52,112,"Gallery & tower" if upper else "Floor & undercroft",57,PAPER,True)
    label(1620,115,"136 × 112 m      /      +X  →      +Y  ↓",26,DIM,True,"rm")
    line([(52,158),(2100,158)],"#354757",2)
    line([(1660,188),(1660,1516)],"#354757",2)
    # Draw the lower cut first. Fade it beneath the upper platforms.
    for level in range(1+upper):
        if level:
            d.rectangle([p(-68,-56),p(68,56)],"#293947")
        for i,(x,y,z,w,h,r,key,yaw,shape) in sorted(enumerate(a.parts),key=lambda pair:sum(pair[1][k] for k in (2,5))):
            if key not in ("deck","floor","wall","cover","iron","rim") or i in a.pitch:
                continue
            if abs(x)>=68 or abs(y)>=56 or z>8:
                continue
            top = round(z+r,2)
            if level:
                if top<=3.2:
                    continue
            elif z>1.95:
                continue
            c,s = cos(radians(yaw)),sin(radians(yaw))
            def pt(u,v):
                return p(x+u*w*c-v*h*s,y+u*w*s+v*h*c)
            color = "#202b39"
            if key in ("deck","floor") or (top==-4 and key=="wall"):
                color = ELEV.get(top,ELEV[4] if top>0 else ELEV[-4])
            if top>8 and z>5:
                continue
            if shape=="Cylinder":
                d.ellipse([pt(-.5,-.5),pt(.5,.5)],color,INK,2)
            else:
                d.polygon([pt(-.5,-.5),pt(.5,-.5),pt(.5,.5),pt(-.5,.5)],color,INK,2)
                if shape=="Ramp":
                    for k in range(-4,5):
                        line([pt(-.45,k/10),pt(.45,k/10)],INK,2)
    if not upper:
        d.rectangle([p(-2.5,-2.5),p(2.5,2.5)],"#ef5447",INK,3)
        d.rectangle([p(-5,14),p(5,31)],ELEV[-8],INK,3)
        for y in range(15,31,2):
            line([p(-4.9,y),p(-4.9,y+1)],PAD,3)
            line([p(4.9,y),p(4.9,y+1)],PAD,3)
        for q,r in zip(a.lap,a.lap[1:]):
            start,end = p(*q),p(*r)
            count = max(1,round(dist(start,end)/19))
            for k in range(count):
                segment = [tuple(u+(v-u)*t/count for u,v in zip(start,end)) for t in (k,k+.52)]
                line(segment,BG,7)
                line(segment,PAPER,4)
        for x,y in a.shafts:
            label(*p(x,y),"K",26,JUMP,True,"mm",2)
    for src,dst,_ in a.pads:
        if (src[2]>=4)==upper and src[2]<12:
            arrow(p(*src),p(*dst))
    for i,(x,y,z,yaw) in enumerate(a.bars):
        if (z>5)!=upper:
            continue
        v = [p(x-j*sin(radians(yaw)),y+j*cos(radians(yaw))) for j in (-2,2)]
        line(v,INK,11)
        line(v,BAR,5)
        for end in v:
            dot(end,6,BAR)
    if upper:
        for loc in a.anchors:
            diamond(p(*loc),BAR)
        for loc in a.marks:
            if loc[2]<12:
                x,y,z = loc
                dx,dy = {(0,-6):(2.3,-1),(-48,12):(0,-2),(19,41):(0,-3)}.get((x,y),(0,0))
                line([p(x,y),p(x+dx,y+dy)],PRIZE,3)
                diamond(p(x+dx,y+dy),PRIZE)
        for src,dst in a.gaps:
            arrow(p(*src),p(*dst),JUMP)
    for i,(x,y,z,yaw) in enumerate(a.starts):
        if (z>0)==upper:
            dot(p(x,y),16,PAPER)
            label(*p(x,y),str(i+1),19,INK,True,"mm")
    for x,y,txt in [(-57,1,"CLOISTER"),(0,-24.8,"WHEEL HALL"),(48,1,"TOWER"),
                    (0,-49,"REAR VIADUCT"),(0,46,"WORKS")]:
        label(*p(x,y),txt,20,PAPER,True,"mm",4)
    line([(60,1525),(290,1525)],PAPER,6)
    for x in (60,175,290):
        line([(x,1516),(x,1535)],PAPER,4)
    label(315,1524,"20 m",23)
    label(1620,1524,"Amber arrows begin on this tier and end one tier higher.",23,DIM,False,"rm")

    label(1702,220,"ROUTE KEY",23,PAD,True)
    arrow((1714,281),(1780,281))
    line([(1714,341),(1780,341)],BAR,6)
    for x in (1714,1780):
        dot((x,341),7,BAR)
    diamond((1746,401),BAR)
    diamond((1746,461),PRIZE)
    dot((1746,521),17,PAPER)
    label(1746,521,"1",19,INK,True,"mm")
    arrow((1714,581),(1780,581),JUMP)
    for i,txt in enumerate(("Pad to landing","Monkey bar","Grapple target","Power marker","Player start","Dash gap")):
        label(1814,281+i*60,txt,25)
    if not upper:
        for x in (1714,1741,1768):
            line([(x,633),(x+14,633)],PAPER,4)
        label(1814,633,"Ground circuit",25)
    label(1702,674,"HEIGHTS",23,PAD,True)
    for i,(z,col) in enumerate(ELEV.items()):
        x,y = 1703+i%2*193,735+i//2*51
        d.rectangle((x,y-14,x+42,y+14),col,"#849aad")
        label(x+55,y,f"{z} m")
    if upper:
        label(1702,930,"WINDING TOWER",23,PAD,True)
        label(1702,981,"Seven lifts, clockwise from 0 m",24)
        for k in range(4):
            x,y = [(1770,1110),(2012,1110),(2012,1350),(1770,1350)][k]
            d.rectangle((x-54,y-54,x+54,y+54),ELEV[0],INK,2)
            label(x,y-16,str(k*4)+" m",24,PAPER,True,"mm")
            label(x,y+16,str(k*4+16)+" m",24,PAPER,True,"mm")
        for x,y,u,v in [(1844,1110,1938,1110),(2012,1185,2012,1275),(1938,1350,1844,1350),
                         (1770,1275,1770,1185)]:
            arrow((x,y),(u,v))
        label(1702,1465,"Second pass ends at 28 m.",24)
        diamond((1830,1370),PRIZE)
    else:
        label(1702,927,"LOW ROUTES",23,PAD,True)
        for i,(title,one,two) in enumerate([
                ("Hot sump","Avoid the red grate. Use the","side pads to climb in two hops."),
                ("Service bypass","Follow the gold strips under","the hall to the works."),
                ("Kick shafts","Alternate jumps between the","green-striped walls at K.")]):
            y = 1002+i*170
            label(1702,y,title,28,PAPER,True)
            label(1702,y+47,one,24,DIM)
            label(1702,y+83,two,24,DIM)
    im.save(OUT/("plan_high.png" if upper else "plan.png"))


if __name__=="__main__":
    sheet(False)
    sheet(True)
