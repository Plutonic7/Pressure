"""Build the printable maquettes and full-height scenery from the same floor polygons."""
from math import *



def V(a): return [round(float(t),4) for t in a]
def P(pts): return [V(p) for p in pts]
def box(x,y,w,d,bevel=0,rot=0):
    a=w/2;b=d/2;s=sin(radians(rot));c=cos(radians(rot));k=bevel
    p=([(-a+k,-b),(a-k,-b),(a,-b+k),(a,b-k),(a-k,b),(-a+k,b),(-a,b-k),(-a,-b+k)] if k else [(-a,-b),(a,-b),(a,b),(-a,b)])
    return P([(x+c*i-s*j,y+s*i+c*j) for i,j in p])
def reg(x,y,r,n,rot=0):
    return P([(x+r*cos(radians(rot+360*i/n)),y+r*sin(radians(rot+360*i/n))) for i in range(n)])
def lane(a,b,w):
    x,y=a[:2];u,v=b[:2];k=w/2/hypot(x-u,y-v);dx=(v-y)*k;dy=(x-u)*k
    return P([(x+dx,y+dy),(u+dx,v+dy),(u-dx,v-dy),(x-dx,y-dy)])
def signed(p):
    return sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(p,p[1:]+p[:1]))/2

from collections import defaultdict

BASE={
'Ink':'#252334','Shadow':'#423e4b','Edge':'#433337','Tarmac':'#514651','Ground':'#786e68','Line':'#a39681',
'Ivory':'#f6e5c5','Stone':'#d0b995','Flank':'#a98f76','Brass':'#dea44c','Metal':'#665050','Black':'#251e24',
'Teal':'#6acdc6','Mint':'#a9f5df','Ember':'#f56b45','Butter':'#ffd277','Pink':'#ff6570','Green':'#498776',
'Paper':'#fdf1d8','Rose':'#a83b35','Blue':'#405775','Glass':'#83b3b0','White':'#fff7df','Rail':'#f6be58'}
PAL=[
 {'Ground':'#716765','Line':'#9d8982','Paint':'#b03b28','Roof':'#ca5235','Tint':'#ec835f','Highlight':'#ffb567','Black':'#301b1d'},
 {'Ground':'#506263','Line':'#788383','Paint':'#1e6e65','Roof':'#278c7e','Tint':'#67bc96','Highlight':'#dfed95','Black':'#112e34'},
 {'Ground':'#665f71','Line':'#897f91','Paint':'#574070','Roof':'#79619e','Tint':'#a389ba','Highlight':'#f5ad76','Black':'#2d203e'}]
def add(a,b):return tuple(u+v for u,v in zip(a,b))
def sub(a,b):return tuple(u-v for u,v in zip(a,b))
def mul(a,t):return tuple(b*t for b in a)
def unit(a):return mul(a,1/sqrt(sum(v*v for v in a)))
def cross(a,b):return (a[1]*b[2]-b[1]*a[2],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def cen(p):return tuple(sum(x)/len(p) for x in zip(*p))
def mix(a,b,t):return add(mul(a,1-t),mul(b,t))
def join(p):return zip(p,p[1:]+p[:1])
def shrink(poly,k):
    c=cen(poly)
    return [mix(c,p,k) for p in poly]
def axes(a):
    c=cos(radians(a));s=sin(radians(a))
    return (c,s,0),(-s,c,0),(0,0,1)
def pol(r,a):return (r*cos(radians(a)),r*sin(radians(a)))
def tr(p,ax,v):return tuple(x+sum(ax[j][i]*z for j,z in enumerate(v)) for i,x in enumerate(p))

class Model:
    def __init__(self,a):
        self.arena=a
        self.pal=BASE|PAL[['post','leaf','mask'].index(a.sigil)]
        self.data=defaultdict(lambda:[[],[],[]])
        self.group='01 | Foundation';self.key='Plinth';self.visibility='both'
    def batch(self,g,n,vis='both'):
        self.group=g;self.key=n;self.visibility=vis
    def mesh(self,p,faces,mat):
        vert,idx,colors=self.data[(self.group,self.key,self.visibility)]
        n=len(vert)
        vert.extend(p)
        idx.extend([[v+n for v in f] for f in faces])
        if isinstance(mat,str):colors.extend([mat]*len(faces))
        else:colors.extend(mat)
    def prism(self,p,b,t,mat='Stone',side=None):
        if signed(p)<0:p=p[::-1]
        face=[(x,y,t if isinstance(t,(float,int)) else t[i]) for i,(x,y) in enumerate(p)]
        pts=[(x,y,b if isinstance(b,(float,int)) else b[i]) for i,(x,y) in enumerate(p)]+face
        n=len(p)
        self.mesh(pts,[list(range(n-1,-1,-1)),list(range(n,2*n))]+[[i,(i+1)%n,(i+1)%n+n,i+n] for i in range(n)],[side or mat,mat]+[side or mat]*n)
    def cub(self,p,w,d,h,mat,orient=None):
        if not orient:orient=axes(0)
        pts=[tr(p,orient,[i*w/2,j*d/2,l*h/2]) for l in (-1,1) for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]]
        self.mesh(pts,[(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],mat)
    def rod(self,p,q,r,mat,n=8,r2=None):
        if dist(p,q)<.001:return
        w=unit(sub(q,p));u=unit(cross(w,(0,0,1) if abs(w[2])<.95 else (0,1,0)));v=cross(w,u)
        pts=[]
        for pt,rd in [(p,r),(q,r if r2 is None else r2)]:
            for j in range(n):
                theta=j*2*pi/n
                pts.append(add(pt,add(mul(u,rd*cos(theta)),mul(v,rd*sin(theta)))))
        self.mesh(pts,[list(range(n-1,-1,-1)),list(range(n,n*2))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)],mat)
    def rim(self,poly,z,r,mat,n=6):
        for u,v in join(poly):self.rod((*u,z),(*v,z),r,mat,n)
    def hoop(self,p,r,w,mat,n=24,ori=None):
        ax=ori or axes(0)
        pts=[tr(p,ax,(*pol(r,j*360/n),0)) for j in range(n)]
        for u,v in join(pts):self.rod(u,v,w,mat,5)
    def floor(self):
        a=self.arena
        self.batch('01 | Base','Shadow line')
        self.prism(shrink(a.ring,1.026),-1.7,-.43,'Black','Ink')
        self.prism(shrink(a.ring,1.025),-.6,-.49,'Brass')
        self.prism(shrink(a.ring,1.018),-.43,-.04,'Black')
        self.prism(a.ring,-.04,0,'Ground')
        self.batch('01 | Base','2 m seams')
        for swap in (0,1):
            for i in range(2,int([a.width,a.depth][swap])+1,2):
                hits=[]
                for e,f in join(a.ring):
                    x=e[swap];u=f[swap];y=e[1-swap];v=f[1-swap]
                    if (x>i)!=(u>i):hits.append(y+(i-x)/(u-x)*(v-y))
                hits.sort()
                for y,v in zip(hits[::2],hits[1::2]):
                    if v-y<.1:continue
                    d=.026 if i%10 else .048
                    c=(i,(y+v)*.5);w=(d,v-y)
                    self.cub((*(c[::-1] if swap else c),.004),*(w[::-1] if swap else w),.006,'Line')
        self.batch('01 | Base','Boundary')
        for e,f in join(a.ring):
            length=dist(e,f);E=unit(sub(f,e))
            N=(E[1],-E[0])
            line=lambda l,o: add(add(e,mul(E,l)),mul(N,o))
            p=lane(line(-.16,.24),line(length+.16,.24),.54)
            self.prism(p,-.29,.88,'Stone','Flank')
            self.prism(p,.88,1.01,'Ivory','Brass')
            self.prism(box(*e,.85,.85,.14),0,1.24,'Brass','Black')
            for j in range(1,ceil(length/5)):
                self.prism(box(*line(j*length/ceil(length/5),.19),.43,.43),.24,1.11,'Brass')
        self.batch('09 | Full height','Perimeter', 'full')
        for e,f in join(a.ring):
            E=unit(sub(f,e));N=(E[1],-E[0]);L=dist(e,f);off=lambda t,r:add(add(e,mul(E,t)),mul(N,r))
            self.prism(lane(off(-.22,.24),off(L+.22,.24),.54),1.01,15,'Black','Shadow')
            for j in range(max(1,round(L/5))):
                x1=L*j/max(1,round(L/5));x2=L*(j+1)/max(1,round(L/5))
                if x2-x1<1:continue
                self.prism(lane(off(x1+.36,-.045),off(x2-.36,-.045),.08),2.4,10.2,'Black')
                self.prism(lane(off(x1+.46,-.09),off(x2-.46,-.09),.04),2.6,10.0,'Tarmac')
                self.prism(lane(off(x1+.55,-.13),off(x2-.55,-.13),.05),9.25,9.43,'Brass')
                self.prism(lane(off(x1,-.06),off(x1+.3,-.06),.21),.6,13,'Flank')
    def part(self,j,o):
        p=o['p'];t=o['h'];b=o['b'];key=o['n'];k=o['k'];n=f'{j+1:02d}  {key}'
        if k=='gate':
            self.batch('06 | Flats',n,'state'+str(o['closed']))
            x,y=cen(p)
            self.prism(p,b,t,'Paint')
            for l in (-1,1):
                for i in [-2.65,-1.35,0,1.35,2.65]:
                    self.cub((x+i,y+1.23*l,2.5),.09,.18,4.6,'Brass')
                for z in [.2,2.2,4.65]:self.cub((x,y+1.28*l,z),5.7,.15,.1,'Brass')
                self.cub((x,y+l*1.33,2.65),1.4,.12,1.4,'Butter')
            return
        if k in ['wall','lintel']:
            self.batch('02 | Architecture',n)
            cut=(6.2 if k=='lintel' else (5.3 if self.arena.sigil!='leaf' else 5.05))
            if 'Painted brick' in key:cut=6.2
            if 'post slots' in key:cut=6.45
            if 'glazing' in key:cut=6.5
            if 'Ticket booth' in key:cut=5.15
            self.prism(p,b,cut,'Stone','Stone')
            self.prism(shrink(p,1.006),b,b+.26,'Metal')
            self.prism(shrink(p,1.007),b+.32,b+.42,'Brass')
            self.prism(p,cut-.4,cut-.29,'Flank')
            self.prism(shrink(p,1.014),cut-.23,cut,'Ivory')
            self.batch('04 | Cutaway caps',n,'cut')
            self.prism(shrink(p,.91),cut,cut+.07,'Flank')
            self.prism(shrink(p,.86),cut+.07,cut+.10,'Ivory')
            self.batch('09 | Full height',n,'full')
            self.prism(p,cut,t,'Ivory','Stone')
            self.prism(shrink(p,1.009),cut+.8,cut+1.16,'Black')
            self.rim(p,t,.15,'Brass')
            self.batch('05 | Joinery',n)
            for x,y in shrink(p,.72):
                self.rod((x,y,cut+.10),(x,y,cut+.146),.062,'Brass',6)
            for l,r in join(p):
                length=dist(l,r)
                if length<2.3 or k=='lintel':continue
                E=unit(sub(r,l));N=(E[1],-E[0]);f=lambda x,d,z:(*add(l,add(mul(E,x),mul(N,d))),z)
                num=max(1,round(length/3.1))
                if 'post slots' in key:num=round(length/2.1)
                for i in range(num):
                    left=length*i/num;right=length*(i+1)/num
                    self.prism(lane(f(left+.17,.014,0),f(right-.17,.014,0),.05),.76,cut-.75,'Flank')
                    self.prism(lane(f(left+.32,.05,0),f(right-.32,.05,0),.04),.94,cut-.94,'Stone')
                    if 'post slots' in key:
                        for z in [1.45,2.45,3.45,4.45]:
                            self.prism(lane(f(left+.37,.075,0),f(right-.37,.075,0),.055),z,z+.6,'Black')
                            self.prism(lane(f(left+.49,.105,0),f(right-.49,.105,0),.04),z+.07,z+.27,'Brass' if i%3 else 'Paper')
                    elif self.arena.sigil=='mask' and ('shop' in key or 'Scenery' in key or 'Painted brick' in key):
                        self.prism(lane(f(left+.5,.11,0),f(right-.5,.11,0),.05),1.69,cut-1.13,'Black')
                        for z in [1.9,3.2]:self.prism(lane(f(left+.5,.14,0),f(right-.5,.14,0),.06),z,z+.11,'Brass')
                        self.rod(f((left+right)/2,.16,1.69),f((left+right)/2,.16,cut-1.13),.045,'Brass')
                    else:
                        self.rod(f((left+right)/2,.08,1.55),f((left+right)/2,.08,cut-1.45),.057,'Brass')
        if k in ['deck','terrace']:
            self.batch('03 | Traversal',n)
            self.prism(p,b,t-.13,'Black','Black')
            self.prism(p,max(t-.4,b),t-.26,'Brass')
            self.prism(p,t-.13,t,'Roof','Paint')
            self.rim(shrink(p,.96),t+.02,.055,'Highlight')
            self.rim(shrink(p,.87),t+.016,.023,'Tint',4)
        if k=='ramp':
            self.batch('03 | Traversal',n)
            a,d=o['axis'];w=dist(p[0],p[-1]);F=unit(sub(d,a));N=(-F[1],F[0])
            r=lane(a,d,w);self.prism(r,-.025,[.015,t,t,.015],'Roof','Paint')
            for s in [-1,1]:
                st=mul(N,s*(w/2-.15))
                self.rod((*add(a,st),.05),(*add(d,st),t+.03),.062,'Highlight')
            for k in range(1,12):
                u=mix(a,d,k/12);z=t*k/12+.029
                self.rod((*add(u,mul(N,-w*.42)),z),(*add(u,mul(N,w*.42)),z),.029,'Tint',5)
        if k=='cover':
            self.batch('02 | Architecture',n)
            self.prism(p,b,t,'Flank','Metal')
            self.prism(p,t-.34,t-.22,'Brass')
            self.prism(shrink(p,.85),t,t+.05,'Stone')
            q=shrink(p,.76)
            for j in range(2):self.rod((*q[j*(len(q)//4)],t+.065),(*q[j*(len(q)//4)+len(q)//2],t+.065),.048,'Brass')

    def marks(self):
        a=self.arena
        for j,r in enumerate(a.runs):
            self.batch('07 | Movement','Wall %02d'%(j+1))
            u,v=r['a'],r['b'];z=r['h']
            for b,k in [(.32,.095),(.64,.04),(1.71,.08)]:
                self.rod((*u,z+b),(*v,z+b),k,'Rail')
            for f in range(round(dist(u,v)/1.25)):
                t=mix(u,v,(f+.5)/round(dist(u,v)/1.25))
                self.rod((*t,z+.36),(*t,z+.63),.075,'Rail')
        for j,m in enumerate(a.pads):
            self.batch('07 | Movement','Launch %02d'%(j+1))
            p=m['a'];q=m['b'];x,y,z=p
            a0=degrees(atan2(q[1]-y,q[0]-x))
            ax=axes(a0)
            self.prism(box(x,y,2.28,2.5,.43,a0),z+.015,z+.12,'Black')
            self.rim(box(x,y,2.21,2.43,.4,a0),z+.13,.069,'Brass')
            for t in [-.38,.29]:
                for i in (-1,1):
                    self.rod(tr(p,ax,(t-.27,i*.65,.14)),tr(p,ax,(t+.24,0,.14)),.124,'Butter',6)
            for t in [-.36,.36]:
                self.rod(tr(q,ax,(t,-1.1,.07)),tr(q,ax,(t,1.1,.07)),.082,'Paper')
        for j,m in enumerate(a.hooks):
            self.batch('07 | Movement','Ring %02d'%(j+1))
            p=m['b'];yaw=degrees(atan2(m['a'][1]-p[1],m['a'][0]-p[0]))
            u,v,w=axes(yaw)
            self.hoop(p,.65,.135,'Teal',16,(v,w,u))
            self.rod(add(p,mul(u,-.29)),add(p,mul(u,.29)),.17,'Butter',8)
            self.rod(add(p,(0,0,.68)),add(p,(0,0,1.1)),.13,'Brass')
            self.batch('09 | Full height','Ring chain %02d'%j,'full')
            self.rod(add(p,(0,0,1.1)),(p[0],p[1],16),.05,'Metal')
        for j,m in enumerate(a.bars):
            self.batch('07 | Movement','Batten %02d'%(j+1))
            x,y,z=m['p'];d=pol(m['l']/2,m['angle'])
            self.rod((x-d[0],y-d[1],z),(x+d[0],y+d[1],z),.092,'Teal')
            for l in [-1,1]:
                p=(x+l*d[0],y+l*d[1],z)
                self.rod(p,(p[0],p[1],z+.32),.16,'Brass')
                self.batch('09 | Full height','Batten chain %02d'%j,'full')
                self.rod(p,(p[0],p[1],14),.037,'Metal')
                self.batch('07 | Movement','Batten %02d'%(j+1))
    def ornaments(self):
        a=self.arena
        for j,m in enumerate(a.landmarks):
            k=m['key'];x,y,z=m['p'];r=m['yaw']
            self.batch('05 | Joinery','Motif %02d %s'%(j+1,k))
            if k in ['pool','stamp']:
                for radius,mat,width in [(2.4,'Brass',.08),(2.7,'Stone',.034),(3.2,'Brass',.058)]:
                    self.hoop((x,y,.032),radius,width,mat,36)
                for i in range(18):
                    for s in [-1,1]:
                        self.rod((*add((x,y),pol(2.43,i*20+s*8)),.036),(*add((x,y),pol(3.13,i*20)),.036),.042,'Brass')
                self.rod((x,y,.01),(x,y,.048),2.27,'Teal' if k=='pool' else 'Rose',32)
            elif k=='mail':
                for view,ht in [('cut',6.6),('full',14.1)]:
                    self.batch('05 | Joinery','Letters %02d'%j,view)
                    for i in range(3):
                        yaw=r+(i-1)*8
                        u,v,w=axes(yaw);angle=radians(12+i*12)
                        ori=(u,add(mul(v,cos(angle)),mul(w,-sin(angle))),add(mul(w,cos(angle)),mul(v,sin(angle))))
                        pos=(x+(i-1)*.42,y,ht+1.28+i*.32)
                        at=lambda a,b,c:tr(pos,ori,(a,b,c))
                        self.cub(pos,6.1,3.75,.185,['Paint','Brass','Paper'][i],ori)
                        for sign in (-1,1):
                            self.rod(at(3*sign,-1.8,.105),at(0,.44,.105),.052,'Flank')
                            self.rod(at(3*sign,1.8,.105),at(sign*.67,.04,.105),.052,'Flank')
                        self.rod(at(0,.17,.12),at(0,.17,.35),.55,'Rose',14)
                        self.hoop(at(0,.17,.35),.32,.052,'Brass',12,ori)
                    for l in [-1,1]:
                        self.rod((x+l*7,y,ht),(x+l*7,y,ht+.45),1.32,'Black',12)
                        self.rod((x+l*7,y,ht+.45),(x+l*7,y,ht+1.6),.67,'Brass',12)
                        self.rod((x+l*7,y,ht+1.6),(x+l*7,y,ht+1.83),.8,'Black',12)
            elif k in ('bud','fern','thorn'):
                for view,ht in [('cut',6.62),('full',14.1)]:
                    self.batch('05 | Joinery','Orchid %02d'%j,view)
                    tint={'bud':'Paper','fern':'Tint','thorn':'Ember'}[k]
                    p=(x,y,ht+.05);q=(x+.3,y,ht+2.7)
                    self.rod(p,q,.19,'Brass',9)
                    self.rod(q,add(q,(0,0,1.04)),.65,'Brass',10,.35)
                    for i in range(8):
                        q2=add(q,(0,0,i%2*.18))
                        u,v,w=axes(i*45+r)
                        t=3.65 if i%2 else 2.71
                        loc=lambda dx,dy,dz:tr(q2,(u,v,w),(dx,dy,dz))
                        ps=[loc(.04,0,0),loc(t*.53,-.78,.04),loc(t,0,1.5 if i%2 else 2.4),loc(t*.53,.78,.04),loc(t*.53,0,.61)]
                        self.mesh(ps,[(0,1,4),(1,2,4),(2,3,4),(3,0,4)],[tint,'Ivory' if i%2 else tint,tint,'Tint' if i%2 else tint])
                        for s,b in join(ps[:4]):self.rod(s,b,.038,'Brass',5)
                        for s in (0,2):self.rod(ps[s],ps[4],.04,'Brass',5)
                        if i%2:
                            base=loc(0,0,-2.3);end=loc(2.2,0,-.6)
                            self.mesh([base,loc(1,-.62,-1.63),end,loc(1,.62,-1.63)],[(0,1,2),(0,2,3)],'Green')
                            self.rod(base,end,.034,'Brass',6)
            elif k=='street':
                for view,ht in [('cut',5.45),('full',14.15)]:
                    self.batch('05 | Joinery','Painted skyline %02d'%j,view)
                    for i in [-1,0,1]:
                        n=x+i*4.6;h=2.9-(i*i)*1.18
                        self.cub((n,y,ht+h/2),4.3,2.45,h,'Paint')
                        self.mesh([(n+dx,y+dy,ht+h+dz) for dy in (-1.42,1.42) for dx,dz in ((-2.4,0),(0,2.1),(2.4,0))],[(0,2,1),(3,4,5),(0,1,4,3),(1,2,5,4),(2,0,3,5)],['Tint','Tint','Black','Black','Black'])
                        for s in [-1,1]:
                            for l in [-1,1]:
                                self.cub((n+l,y+1.25*s,ht+.85),.71,.13,1.06,'Butter')
                            for l in [-1,1]:
                                self.rod((n+l*2.4,y+1.45*s,ht+h),(n,y+1.45*s,ht+h+2.11),.077,'Brass')
            elif k=='eyes':
                self.batch('05 | Joinery','Painted proscenium')
                for x1 in (15,43):
                    for s in [-1,1]:
                        self.rod((x1+3.3*s,y,6.2),(x1+3.3*s,y,8.1),.2,'Brass',8)
                        self.rod((x1+3.3*s,y,8.1),(x1,y,9.65),.25,'Paint',8)
                        for i in range(4):
                            px=x1+s*(i+.5)*.77
                            self.rod((px,y,6.3),(px,y,8.77-.35*i),.068,'Brass')
                    self.rod((x1,y,8.17),(x1,y,10.66),.23,'Brass',7)
    def build(self):
        self.floor()
        for i,o in enumerate(self.arena.parts):self.part(i,o)
        self.marks()
        self.ornaments()
        return self

def decorate(m):
    a=m.arena
    for j,o in enumerate(a.parts):
        n=o['n'];p=o['p']
        x,y=cen(p);t=o['h']
        if o['k']=='deck':
            m.batch('09 | Full height','Suspension %02d'%j,'full')
            for i in range(0,len(p),max(1,len(p)//3)):
                px,py=p[i]
                # Cable loops are set just beyond the fascia.
                dx,dy=unit((px-x,py-y));px+=dx*.09;py+=dy*.09
                m.rod((px,py,t-.33),(px,py,16),.039,'Metal',6)
                m.rod((px,py,t-.43),(px,py,t+.19),.102,'Brass',6)
                m.rod((px,py,14.1),(px,py,15),.138,'Brass',6)
            m.batch('05 | Joinery','Underside %02d'%j)
            m.rim(shrink(p,.92),o['b']-.025,.063,'Brass')
        if o['k']=='wall':
            # Lacquered lancets on the sides of the important partitions.
            show=any(w in n for w in ('scale','trellis','potting screen','Piano','Ticket booth','letter cage','partition','Tailor','Silks','Stage doors','pigeonholes','drop box'))
            if not show:continue
            m.batch('05 | Joinery','Lancets %02d'%j)
            for e,f in join(p):
                if dist(e,f)<2.8:continue
                d=unit(sub(f,e));u=(*d,0);v=(0,0,1);w=(u[1],-u[0],0)
                seg=max(1,round(dist(e,f)/3.1))
                for k in range(seg):
                    b=(*mix(e,f,(k+.5)/seg),0)
                    at=lambda x,z,s=.13:tr(b,(u,v,w),(x,z,s))
                    shape=[(-.67,1.12),(.67,1.12),(.67,2.97),(.53,3.34),(0,3.95),(-.53,3.34),(-.67,2.97)]
                    m.mesh([at(*q) for q in shape],[list(range(len(shape)))],'Black')
                    for I,J in join(shape):m.rod(at(*I),at(*J),.062,'Brass',6)
                    lo=[(-.48,1.3),(-.1,1.3),(-.1,2.68),(-.29,3.04),(-.48,2.68)]
                    for s in [-1,1]:
                        m.mesh([at(x*s,z,.145) for x,z in lo],[list(range(5)) if s==1 else list(range(4,-1,-1))],'Tint')
                    m.rod(at(0,3.27,.135),at(0,3.27,.18),.174,'Brass',8)
    for i,run in enumerate(a.runs):
        w=run['h'];v=unit(sub(run['b'],run['a']));q=(-v[1],v[0])
        m.batch('07 | Movement','Race line %02d'%i)
        sg=-1 if a.sigil=='leaf' or (a.sigil=='mask' and i==1) else 1
        if a.sigil=='mask':v=mul(v,-1);sg=-sg
        for f in [.19,.79]:
            k=mix(run['a'],run['b'],f)
            if a.sigil=='leaf' and f>.5:continue
            if a.sigil=='leaf':sg=1; k=mix(run['a'],run['b'],.35)
            for t in [-.68,0,.68]:
                c=add(add(k,mul(v,t)),mul(q,1.42*sg))
                for s in [-1,1]:
                    e=add(c,add(mul(v,-.24),mul(q,.45*s)))
                    b=add(c,mul(v,.19))
                    m.rod((*e,w+.045),(*b,w+.045),.071,'Paper',5)
    if a.sigil=='mask':
        for x,y,w,ang in [(15,34,6,0),(29,34,6.8,0),(43,34,6,0)]:
            m.batch('05 | Joinery','Threshold %d'%x)
            for s in [-1,1]:
                m.cub((x,y+1.82*s,.022),w-.35,.1,.019,'Brass')
                for j in [-2,-1,0,1,2]:
                    m.cub((x+j,y+2.22*s,.03),.36,.36,.025,'Ivory' if x==29 else 'Tint',axes(45))
        for x,y in [(15,34),(43,34)]:
            m.batch('05 | Joinery','Pulley %d'%x)
            for s in [-1,1]:
                m.cub((x+s*3.12,y,3.01),.3,2.62,5.98,'Paint')
                for i in range(6):
                    m.cub((x+s*3.12,y,.45+i*.93),.32,2.68,.18,'Brass')
                for q in [-1,1]:
                    m.cub((x,y+q*1.3,5.57),6.5,.2,.61,'Paint')
                    for j in range(-5,6):m.rod((x+.53*j,y+q*1.38,5.58),(x+.53*j,y+q*1.48,5.58),.125,'Butter',7)
    if a.sigil=='leaf':
        for i in range(3):
            u,v,w=axes(i*120)
            for j in range(-3,4):
                p=tr((33.0788,35,0),(u,v,w),(j*.38,-4.69+.24*abs(j),.04))
                m.cub(p,.22,.22,.025,'Brass',axes(45+120*i))
    return m
