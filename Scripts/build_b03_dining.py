"""Run build_b03_maps.ps1 -Dining first. Centimetres, Y up, +Z front.

Sizes are estimated from the reference renders (door height 210); adjust them in the app.
"""
from math import sin, cos, tau, radians, hypot
from b03_model import Model, Pack, panel, face, saved

pack = Pack("b03-dining","1.2.0","餐廚中島區")
tiles = dict(whitewash=1.8,oak=1.8,stone=1.2,terrazzo=.6,marble=1.6,black=.5,leather=.4)


def finish(model,name,key,rough,metal=0):
    group=model.material(name,(1,1,1),rough,key,metal)
    group_tiles[id(group)]=tiles[key]
    return group


group_tiles={}


def board(group,x,y,z,w,h,d,r=.2,upright=False):
    # The wood maps run their grain along U; upright turns it vertical.
    temp=[]
    panel(temp,x,y,z,w,h,d,r)
    scale=1.8/group_tiles[id(group)]
    for pos,n,(u,v) in temp:
        u,v=(u-.5)*scale,(v-.5)*scale
        group.append((pos,n,(v,u) if upright else (u,v)))


def slab(group,w,d,y,h,r):
    tile=group_tiles[id(group)]
    temp=[]
    panel(temp,0,0,0,w,d,h,r)
    for (x,v,z),(a,b,c),uv in temp:
        group.append(((x,y/100+h/200+z,d/200-v),(a,c,-b),(.5+x/tile,.5+(d/200-v)/tile)))


def tube(group,rings):
    for a,b in zip(rings,rings[1:]):
        for i in range(len(a)):
            face(group,a[i-1],a[i],b[i],b[i-1])
    for ring in (rings[0][::-1],rings[-1]):
        center=tuple(sum(axis)/len(axis) for axis in zip(*ring))
        for i in range(len(ring)):
            face(group,center,ring[i-1],ring[i])


def leg(group,foot,top,r,r_top,n=16):
    def ring(x,y,z,radius):
        return [(x+radius*cos(i*tau/n),y,z-radius*sin(i*tau/n)) for i in range(n)]
    tube(group,[ring(*foot,r),ring(*top,r_top)])


def cushion(group,center,size,power,steps=14):
    tile=group_tiles[id(group)]
    def vertex(q):
        scale=sum(abs(a)**power for a in q)**(-1/power)
        x,y,z=[a*scale*b/2 for a,b in zip(q,size)]
        nx,ny,nz=[a*abs(a)**(power-2)/b for a,b in zip(q,size)]
        length=hypot(nx,ny,nz)
        return (tuple((a+b)/100 for a,b in zip(center,(x,y,z))),(nx/length,ny/length,nz/length),
                ((x+.5*z)/100/tile,(-y+.7*z)/100/tile))
    for axis in range(3):
        for sign in (-1,1):
            rows=[]
            for j in range(steps+1):
                row=[]
                for i in range(steps+1):
                    q=[0]*3
                    q[axis]=sign
                    q[(axis+1)%3]=sign*(2*i/steps-1)
                    q[(axis+2)%3]=2*j/steps-1
                    row.append(vertex(q))
                rows.append(row)
            for a,b in zip(rows,rows[1:]):
                for i in range(steps):
                    group.extend((a[i],a[i+1],b[i+1],a[i],b[i+1],b[i]))


def save(model,key,name,**props):
    # Centre the footprint on the origin and report the true extents.
    points=[p for g in model.groups for p,n,uv in g]
    low=[min(a) for a in zip(*points)]
    high=[max(a) for a in zip(*points)]
    shift=(-(low[0]+high[0])/2,-low[1],-(low[2]+high[2])/2)
    for g in model.groups:
        for i,(p,n,uv) in enumerate(g):
            g[i]=(tuple(a+b for a,b in zip(p,shift)),n,uv)
    size=[round((b-a)*100,1) for a,b in zip(low,high)]
    model.save("b03-"+key,"B03 "+name,size,**props)
    print(key,size,sum(len(g) for g in model.groups)//3,"triangles")


# Island: open niches and drawers face +Z, the plain whitewashed side faces the dining table.
island=Model(pack)
top=finish(island,"水磨石檯面","terrazzo",.3)
white=finish(island,"洗白木側板與背板","whitewash",.5)
oak=finish(island,"橡木開放格與踢腳","oak",.46)
fronts=finish(island,"淺灰石紋抽屜面板","stone",.42)
W,D,H=125,65,88                      # carcass; the worktop adds 4
front=D/2
slab(top,W+3,D+3,H,4,.6)
board(white,0,0,-front+.9,W,H,1.8,upright=True)
for s in (-1,1):
    board(white,s*(W/2-.9),0,.9,1.8,H,D-1.8,upright=True)
    board(oak,s*(W/2-2.8),42.5,.9,2,43.5,D-1.8,upright=True)
    board(fronts,s*(W/4-.85),8.5,front-.9,W/2-2.3,31.5,1.8)
inner=W-3.6
board(oak,0,0,front-2,inner,8,2)                 # plinth, set back 1 cm
board(oak,0,8,front-2.6,inner,32.5,1)            # behind the drawer gaps
board(oak,0,40.5,.9,inner,2,D-1.8)               # niche floor
board(oak,0,86,.9,inner,2,D-1.8)                 # niche ceiling
board(oak,0,42.5,.9,2,43.5,D-1.8,upright=True)   # divider
board(oak,0,42.5,front-43,inner-4,43.5,1.8,upright=True)
save(island,"island","中島櫃（雙開放格＋雙抽）",kind="cabinet")

# Dining table: sintered-stone top with rounded corners on splayed tapered legs.
table=Model(pack)
stone=finish(table,"白色大理石紋桌面","marble",.16)
frame=finish(table,"霧黑桌腳與底框","black",.38,.3)
slab(stone,130,80,73,2,6)
slab(frame,108,58,71,2,2)
for s in (-1,1):
    for t in (-1,1):
        leg(frame,(s*61,0,t*36),(s*53,71,t*28),1.4,2.5)
save(table,"dining-table","大理石紋四人餐桌",kind="table")

# Dining chair: wrap-around upholstered shell, loose seat pad, splayed black legs.
chair=Model(pack)
leather=finish(chair,"米白皮革椅殼","leather",.56)
pad=finish(chair,"米白皮革坐墊","leather",.56)
legs=finish(chair,"霧黑椅腳","black",.38,.3)
rings=[]
for i in range(41):
    a=radians(-118+236*i/40)
    t=abs(a)/radians(118)
    crest,base,r=80-25*t**2.2,37,1.7
    ring=[]
    for j in range(12):
        phi=(j if j<6 else j-1)*tau/10
        y=(crest-r if j<6 else base+r)+r*sin(phi)
        out=r*cos(phi)+.1*(y-base)
        ring.append((sin(a)*(23+out),y,-cos(a)*(23.5+out)))
    rings.append(ring)
tube(leather,rings)
# Blend facet normals across the curved shell; the end caps stay crisp.
scale=1.8/tiles["leather"]
shared={}
for p,n,uv in leather:
    shared.setdefault(p,[]).append(n)
for i,(p,n,(u,v)) in enumerate(leather):
    near=[m for m in shared[p] if sum(x*y for x,y in zip(m,n))>.75]
    total=[sum(axis) for axis in zip(*near)]
    leather[i]=(p,tuple(x/hypot(*total) for x in total),(u*scale,v*scale))
cushion(leather,(0,38.5,0),(42,4,43),6)
cushion(pad,(0,43.5,1.5),(41,7,42),4)
for s in (-1,1):
    leg(legs,(s*21,0,21),(s*16,38,15),1.1,1.9)
    leg(legs,(s*21,0,-23),(s*16,38,-15),1.1,1.9)
save(chair,"dining-chair","米白包覆餐椅",kind="chair",seat_height_ratio=47/80,
     seat_back_ratio=-.36,seat_depth_ratio=.78,seat_width_ratio=.84)

# Appliance tower that stands against the island's end: door, two open niches, two drawers.
tower=Model(pack)
white=finish(tower,"洗白木櫃體","whitewash",.5)
oak=finish(tower,"橡木層板與踢腳","oak",.46)
fronts=finish(tower,"淺灰石紋門片與抽屜","stone",.42)
W,D,H=60,60,230
for s in (-1,1):
    board(white,s*(W/2-.9),0,-.9,1.8,H,D-1.8,upright=True)
inner=W-3.6
board(white,0,0,-D/2+.9,inner,H,1.8,upright=True)
board(white,0,H-1.8,-.9,inner,1.8,D-1.8)
board(white,0,157,-.9,inner,1.8,D-1.8)           # floor of the door compartment
board(oak,0,0,D/2-3.8,inner,8,2)
board(oak,0,8,D/2-2.8,inner,55.5,1)              # behind the drawer gaps
for y in (8.5,36):
    board(fronts,0,y,D/2-.9,W-.4,27,1.8)
for y in (63.5,110):                             # thick shelves under each niche
    board(oak,0,y,.9,inner,5,D-1.8)
board(fronts,0,159.3,D/2-.9,W-.4,70.3,1.8,upright=True)
save(tower,"appliance-tower","電器高櫃（雙開放格＋雙抽）",kind="storage")


def turn(group,profile,closed=False,n=48):
    rings=[[(r*cos(i*tau/n),y,-r*sin(i*tau/n)) for i in range(n)] for r,y in profile]
    for a,b in zip(rings,rings[1:]+(rings[:1] if closed else [])):
        for i in range(n):
            face(group,a[i-1],a[i],b[i],b[i-1])
    if not closed:
        for ring in (rings[0][::-1],rings[-1]):
            center=(0,ring[0][1],0)
            for i in range(n):
                face(group,center,ring[i-1],ring[i])


# Bell pendants over the island; the app lengthens the cord to reach the ceiling.
for key,title,tint in [("pink","霧粉",(.69,.40,.36)),("grey","淺灰",(.42,.42,.44))]:
    lamp=Model(pack)
    turn(lamp.material(title+"燈罩",tint,.48),
         [(11.5,0),(11.6,.4),(10.6,4),(7.2,9.5),(3.6,13.2),(3,14),(2.5,14),(2.5,13.4),
          (3.2,12.8),(6.8,9.2),(10.2,3.8),(11.2,.2)],True)
    fitting=lamp.material("白色燈頭與吸頂盤",(.88,.87,.84),.4)
    turn(fitting,[(2.5,13.4),(2.5,20),(1.3,21.6),(.5,22)])
    turn(fitting,[(4.4,72.4),(5,73),(5,75)])
    turn(lamp.material("黑色吊線",(.02,.02,.02),.6),[(.28,22),(.28,72.6)],n=10)
    bulb=lamp.material("燈泡",(1,.95,.85),.3)
    lamp.doc["materials"][-1]["emissiveFactor"]=[1,.8,.55]
    turn(bulb,[(1.4,13.4),(2.9,10.5),(2.9,8.4),(1.6,6.6),(.4,6.2)])
    save(lamp,"pendant-"+key,title+"鐘形吊燈",kind="lamp",
         hanging=dict(shade_height_m=.22,shade_diameter_m=.232),
         light=dict(enabled=True,kind="spot",lumens=600,range_m=4,color_temperature_kelvin=3000,
                    spot_angle_degrees=75,position_ratio=[0,6/75,0]))

# Two-seat bench, 100 x 35 x 45. The pad reuses the woven sofa fabric (run bake_sofa.ps1 first).
bench=Model(pack)
bench.target=type("SofaMaps",(),dict(maps=saved/"Materials/b03-sofa"))
fabric=bench.material("霧灰細織布坐墊",(1,1,1),.83,"pebble")
bench.target=pack
group_tiles[id(fabric)]=.64
rails=finish(bench,"橡木座框","oak",.46)
posts=finish(bench,"橡木椅腳","oak",.46)
cushion(fabric,(0,40.75,0),(100,8.5,35),5,20)
board(rails,0,32,0,88,5,27,.4)                   # seat board under the pad
for t in (-1,1):
    board(rails,0,31,t*12.5,84,6,2,.3)
    board(rails,t*42,31,0,2,6,23,.3)
    for s in (-1,1):
        leg(posts,(s*47,0,t*15.2),(s*42.5,37,t*12),1.5,2.5)
for i,(p,n,(u,v)) in enumerate(posts):           # grain runs down the legs
    posts[i]=(p,n,(v,u))
save(bench,"bench","布面雙人長板凳",kind="sofa",seat_height_ratio=.98,
     seat_back_ratio=-.5,seat_depth_ratio=1,seat_width_ratio=.95)
pack.write("Dining")
