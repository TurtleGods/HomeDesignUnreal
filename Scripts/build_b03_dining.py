"""Run build_b03_maps.ps1 -Dining first. Centimetres, Y up, +Z front.

Sizes are estimated from the reference renders (door height 210); adjust them in the app.
"""
from math import sin, cos, tau, radians, hypot
from b03_model import Model, Pack, panel, face, saved

pack = Pack("b03-dining","1.5.0","餐廚中島區")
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


def poly(group,points,want):
    # Convex polygon wound so that its normal follows `want`.
    a,b,c=points[:3]
    x,y,z=(v-u for u,v in zip(a,b))
    l,m,n=(v-u for u,v in zip(a,c))
    if sum(p*q for p,q in zip((y*n-z*m,z*l-x*n,x*m-y*l),want))<0:
        points=points[::-1]
    temp=[]
    for b,c in zip(points[1:],points[2:]):
        face(temp,points[0],b,c)
    scale=1.8/group_tiles[id(group)]
    group.extend((p,n,((u-.5)*scale,(v-.5)*scale)) for p,n,(u,v) in temp)


def plate(group,outline,y,h):
    # Horizontal board with an arbitrary convex outline of (x, z) points.
    cx,cz=[sum(axis)/len(outline) for axis in zip(*outline)]
    poly(group,[(x,y+h,z) for x,z in outline],(0,1,0))
    poly(group,[(x,y,z) for x,z in outline],(0,-1,0))
    for (x,z),(u,w) in zip(outline,outline[1:]+outline[:1]):
        poly(group,[(x,y,z),(u,y,w),(u,y+h,w),(x,y+h,z)],((x+u)/2-cx,0,(z+w)/2-cz))


def span(group,x0,x1,y0,y1,z0,z1,upright=False,r=.2):
    board(group,(x0+x1)/2,y0,(z0+z1)/2,x1-x0,y1-y0,z1-z0,r,upright)


# Sideboard wall beside the dining table, 242 wide: tall pantry on the left, then a counter
# with drawers and doors under wall cabinets that end in open shelves and a rounded corner.
# Every finish is an existing one; the splashback uses the TV set's warm white lacquer.
wall=Model(pack)
oak=finish(wall,"橡木門片、檯面與櫃體","oak",.46)
grey=finish(wall,"淺灰石紋門片與層板","stone",.42)
white=finish(wall,"洗白木櫃體與開放格框","whitewash",.5)
wall.target=type("TvMaps",(),dict(maps=saved/"Materials/b03-tv"))
tile=wall.material("暖白直條壁磚",(1,1,1),.38,"lacquer")
wall.target=pack
group_tiles[id(tile)]=1.8
L,S,R,TOP,BACK=-121,-49,121,221,-30          # left edge, pantry/counter seam, right edge
span(white,L,R,0,TOP,BACK,BACK+1.8,True)
# Pantry, 72 wide and 60 deep, two full-height doors.
for x in (L,S-1.8):
    span(oak,x,x+1.8,0,TOP,BACK+1.8,28.2,True)
span(white,L+1.8,S-1.8,TOP-1.8,TOP,BACK+1.8,28.2)
span(oak,L+1.8,S-1.8,0,7,24,26)
span(oak,L+1.8,S-1.8,7,TOP-2,26.4,27.4)
for x in (L,L+36):
    span(oak,x+.2,x+35.8,7.3,TOP-.3,28.2,30,True)
# Counter run, 170 wide and 55 deep.
span(oak,R-1.8,R,0,87,BACK+1.8,23.2,True)
span(oak,S,R-1.8,0,7,19,21)
span(oak,S,R-1.8,7,86.5,21.4,22.4)
span(oak,S,R,87,91,BACK+1.8,27,r=.5)
for i in range(4):
    span(oak,S+34*i+.2,S+34*i+33.8,7.3,70,23.2,25,True)
span(oak,S+136.2,R-.2,7.3,86.6,23.2,25,True)
for i in range(2):
    span(grey,S+68*i+.2,S+68*i+67.8,70.5,86.6,23.2,25)
# Wall cabinets, 35 deep: three doors, an open column, then the rounded open corner.
LOW,DOORS,OPEN,CORNER=139,S+99,S+131,S+159
span(white,S,DOORS,LOW,LOW+1.8,BACK+1.8,3.2)
span(white,S,DOORS,TOP-1.8,TOP,BACK+1.8,3.2)
for i in range(3):
    span(grey,S+33*i+.2,S+33*i+32.8,LOW+.3,TOP-.3,3.2,5,True)
for x in (DOORS,OPEN-1.8):
    span(white,x,x+1.8,LOW,TOP,BACK+1.8,5,True)
for y in (LOW,165.5,192.5,TOP-1.8):
    span(white,DOORS+1.8,OPEN-1.8,y,y+1.8,BACK+1.8,5 if y in (LOW,TOP-1.8) else 4)
    radius=CORNER-OPEN
    plate(grey,[(OPEN,BACK+1.8),(CORNER,BACK+1.8)]+
          [(OPEN+radius*cos(i*tau/96),5-radius+radius*sin(i*tau/96)) for i in range(25)],y,1.8)
span(grey,DOORS+1.8,CORNER,LOW,TOP,BACK+1.8,BACK+2.6)
# Splashback: a flat field with three courses of raised vertical tiles.
span(tile,S,R,91,LOW,BACK+1.8,BACK+2.4,r=.05)
pitch=(R-S)/63
for row in range(3):
    y0,y1=91+16*row+.15,91+16*row+15.85
    for i in range(63):
        x0,x1=S+pitch*i+.15,S+pitch*(i+1)-.15
        z0,z1=BACK+2.4,BACK+3.2
        poly(tile,[(x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)],(0,0,1))
        poly(tile,[(x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0)],(-1,0,0))
        poly(tile,[(x1,y0,z0),(x1,y0,z1),(x1,y1,z1),(x1,y1,z0)],(1,0,0))
        poly(tile,[(x0,y1,z0),(x1,y1,z0),(x1,y1,z1),(x0,y1,z1)],(0,1,0))
        poly(tile,[(x0,y0,z0),(x1,y0,z0),(x1,y0,z1),(x0,y0,z1)],(0,-1,0))
save(wall,"sideboard-wall","餐邊系統櫃（高櫃＋檯面＋吊櫃）",kind="storage")


def borrow(model,name,key,rough,part,metal=0):
    # A finish baked for another B03 part, so no new material is needed.
    model.target=type("Maps",(),dict(maps=saved/"Materials"/("b03-"+part)))
    group=model.material(name,(1,1,1),rough,key,metal)
    model.target=pack
    group_tiles[id(group)]=1.8
    return group


def plain(model,name,color,rough,metal=0):
    group=model.material(name,color,rough,metal=metal)
    group_tiles[id(group)]=1.8
    return group


def prism(group,profile,x0,x1):
    # Convex (z, y) side profile extruded along X.
    cz,cy=[sum(axis)/len(profile) for axis in zip(*profile)]
    poly(group,[(x1,y,z) for z,y in profile],(1,0,0))
    poly(group,[(x0,y,z) for z,y in profile],(-1,0,0))
    for (z,y),(w,v) in zip(profile,profile[1:]+profile[:1]):
        poly(group,[(x0,y,z),(x1,y,z),(x1,v,w),(x0,v,w)],(0,(y+v)/2-cy,(z+w)/2-cz))


def lathe(group,x,z,profile,n=32):
    temp=[]
    group_tiles[id(temp)]=1.8
    turn(temp,profile,n=n)
    group.extend(((a+x/100,b,c+z/100),normal,uv) for (a,b,c),normal,uv in temp)


# Kitchen run, 225 wide: sink cabinet, an empty 60 cm bay for the dishwasher, two drawers
# and a door. It stands right of the 60 cm fridge space. The basin is part of the worktop
# because objects cannot cut into one another.
base=Model(pack)
white=borrow(base,"暖白烤漆櫃體與門片","lacquer",.38,"tv")
top=borrow(base,"暖白檯面","lacquer",.3,"tv")
steel=plain(base,"不鏽鋼水槽與龍頭",(.72,.73,.74),.28,.9)
L,R,BACK,FRONT,H=-112.5,112.5,-30,28.2,83
BAY=(L+60,L+120)                              # dishwasher bay, left open
span(white,L,BAY[0],0,H,BACK,BACK+1.8)
span(white,BAY[1],R,0,H,BACK,BACK+1.8)
for x0,x1 in ((L,BAY[0]),(BAY[1],R)):
    for x in (x0,x1-1.8):
        span(white,x,x+1.8,0,H,BACK+1.8,FRONT-1.8)
    span(white,x0+1.8,x1-1.8,0,8,FRONT-6,FRONT-4)        # plinth
    span(white,x0+1.8,x1-1.8,8,9.8,BACK+1.8,FRONT-1.8)   # floor
    span(white,x0+1.8,x1-1.8,8,H,FRONT-3.4,FRONT-2.4)    # behind the door gaps
span(white,L+.2,BAY[0]-.2,8.5,H-.5,FRONT-1.8,FRONT)
for y0,y1 in ((8.5,45.3),(45.7,H-.5)):
    span(white,BAY[1]+.2,BAY[1]+59.8,y0,y1,FRONT-1.8,FRONT)
span(white,BAY[1]+60.2,R-.2,8.5,H-.5,FRONT-1.8,FRONT)
# Worktop in four pieces around the basin opening.
SINK=(L+5,L+55,-17,21)                        # x0, x1, z0, z1
span(top,L,SINK[0],H,H+3,BACK,30,r=.05)
span(top,SINK[1],R,H,H+3,BACK,30,r=.05)
span(top,SINK[0],SINK[1],H,H+3,BACK,SINK[2],r=.05)
span(top,SINK[0],SINK[1],H,H+3,SINK[3],30,r=.05)
x0,x1,z0,z1=SINK
span(steel,x0,x1,H-17,H-16.2,z0,z1,r=.05)
for a,b in ((x0,x0+.8),(x1-.8,x1)):
    span(steel,a,b,H-16.2,H+3.1,z0,z1,r=.05)
for a,b in ((z0,z0+.8),(z1-.8,z1)):
    span(steel,x0+.8,x1-.8,H-16.2,H+3.1,a,b,r=.05)
lathe(steel,(x0+x1)/2,(z0+z1)/2,[(2.6,H-16.2),(2.6,H-16)],16)
lathe(steel,x0+12,-23.5,[(2.4,H+3),(2.4,H+4),(1.5,H+5),(1.5,H+31),(1.2,H+31.6)],20)
span(steel,x0+10.9,x0+13.1,H+28,H+30.2,-23.5,-4,r=1)
span(steel,x0+14,x0+19,H+9,H+10.4,-24.2,-22.8,r=.6)
save(base,"kitchen-base","廚房下櫃（含水槽，洗碗機位留空）",kind="cabinet")

# Wall cabinets. Not a "cabinet" type on purpose: things placed below must not land on top.
upper=Model(pack)
white=borrow(upper,"暖白烤漆櫃體與門片","lacquer",.38,"tv")
span(white,-60,60,0,75,-17.5,-15.7)
for x in (-60,58.2):
    span(white,x,x+1.8,0,75,-15.7,15.7)
for y in (0,73.2):
    span(white,-58.2,58.2,y,y+1.8,-15.7,15.7)
span(white,-58.2,58.2,1.8,73.2,14.3,15.3)
for x in (-60,0):
    span(white,x+.2,x+59.8,.3,74.7,15.7,17.5)
save(upper,"kitchen-wall","廚房吊櫃（雙門）",elevation=142,category="kitchen")

# Three-burner gas hob that sits on the worktop.
hob=Model(pack)
glass=plain(hob,"黑色玻璃面板",(.012,.012,.013),.08)
iron=plain(hob,"鑄鐵爐架",(.03,.03,.032),.7,.4)
caps=plain(hob,"爐頭",(.07,.07,.075),.5,.6)
knobs=plain(hob,"旋鈕",(.5,.5,.52),.3,.9)
span(glass,-43,43,0,.8,-22.5,22.5,r=.3)
for x,z,k in ((-27,-2,1),(27,-2,1),(0,-8,.72)):
    lathe(caps,x,z,[(5*k,.8),(5*k,1.7),(3.6*k,2.4)])
    arm=10.5*k
    for a,b in ((-arm,-arm+1),(arm-1,arm)):
        span(iron,x+a,x+b,.8,3.6,z-arm,z+arm,r=.3)
        span(iron,x-arm+1,x+arm-1,2.6,3.6,z+a,z+b,r=.3)
    span(iron,x-arm+1,x-3.6*k,2.6,3.6,z-.5,z+.5,r=.3)
    span(iron,x+3.6*k,x+arm-1,2.6,3.6,z-.5,z+.5,r=.3)
for x in (-9,0,9):
    lathe(knobs,x,17,[(1.9,.8),(1.9,2.6),(1.6,2.9)],20)
save(hob,"cooktop","三口玻璃瓦斯爐",kind="cooktop",category="kitchen",rests_on_surfaces=True,elevation=86)

# Slanted glass range hood, wall mounted above the hob.
hood=Model(pack)
body=borrow(hood,"暖白機身與風管罩","lacquer",.38,"tv")
panel_=plain(hood,"黑色斜面玻璃",(.012,.012,.013),.07)
prism(body,[(0,0),(38,0),(40,5),(40,12),(13,50),(0,50)],-45,45)
prism(panel_,[(40.4,11.4),(41.6,12.3),(14.2,51),(13,50.1)],-46,46)
span(body,-28.5,28.5,50,75,0,30)
save(hood,"hood","斜面玻璃抽油煙機",elevation=142,category="kitchen")

# Entrance shoe cabinet, 102 x 240 x 40: doors above and below a lit display niche,
# a narrow fixed panel on the right and a recessed pale plinth.
shoe=Model(pack)
oak=finish(shoe,"橡木門片與櫃體","oak",.46)
grey=finish(shoe,"淺灰石紋展示格背板","stone",.42)
kick=finish(shoe,"洗白木踢腳","whitewash",.5)
rim=borrow(shoe,"暖白展示格框","lacquer",.38,"tv")
glow=plain(shoe,"展示格燈條",(1,.95,.85),.3)
shoe.doc["materials"][-1]["emissiveFactor"]=[1,.8,.55]
L,R,SEAM,H,KICK,N0,N1=-51,51,31,240,15,97,148     # SEAM: doors end, fixed panel begins
span(kick,L,R,0,KICK,-20,15)
span(oak,L,R,KICK,H,-20,-18.2,True)
for x in (L,R-1.8):
    span(oak,x,x+1.8,KICK,H,-18.2,18.2,True)
for y in (KICK,H-1.8):
    span(oak,L+1.8,R-1.8,y,y+1.8,-18.2,18.2)
span(oak,SEAM+.2,R-.2,KICK+.3,H-.3,18.2,20,True)
for y0,y1 in ((KICK,N0),(N1,H)):
    span(oak,L+1.8,SEAM,y0+1.8,y1,16.8,17.8)
    for x in (L,L+41):
        span(oak,x+.2,x+40.8,y0+.3,y1-.2,18.2,20,True)
for y in (N0,N1-2.5):
    span(rim,L+1.8,SEAM,y,y+2.5,-16,20)
for x in (L+1.8,SEAM-2.5):
    span(rim,x,x+2.5,N0+2.5,N1-2.5,-16,20,True)
span(grey,L+4.3,SEAM-2.5,N0+2.5,N1-2.5,-16,-15.2)
span(glow,-22,2,N1-3.1,N1-2.5,6,8,r=.2)
save(shoe,"shoe-cabinet","玄關鞋櫃（展示格＋四門）",kind="storage",
     light=dict(enabled=True,kind="spot",lumens=260,range_m=1.2,color_temperature_kelvin=3000,
                spot_angle_degrees=70,position_ratio=[-.1,(N1-4)/H,.15],aim=[0,-1,0]))

# Slatted screen that closes the end of the shoe cabinet.
screen=Model(pack)
slats=finish(screen,"橡木格柵","oak",.46)
rails=finish(screen,"橡木橫板","oak",.46)
for i in range(14):
    span(slats,-27+4*i,-25+4*i,0,240,0,3,True,r=.3)
for y in (0,46,92,138,184,230):
    span(rails,-27,27,y,y+10,-2,0)
save(screen,"slat-screen","橡木直條格柵屏風",kind="object")

# Tall cabinet between the entrance door and the fridge space.
tall=Model(pack)
white=finish(tall,"洗白木門片與櫃體","whitewash",.5)
W,D,H=65,60,235
span(white,-W/2,W/2,0,H,-D/2,-D/2+1.8,True)
for x in (-W/2,W/2-1.8):
    span(white,x,x+1.8,0,H,-D/2+1.8,D/2-1.8,True)
span(white,-W/2+1.8,W/2-1.8,H-1.8,H,-D/2+1.8,D/2-1.8)
span(white,-W/2+1.8,W/2-1.8,0,8,D/2-6,D/2-4)
span(white,-W/2+1.8,W/2-1.8,8,H-1.8,D/2-3.4,D/2-2.4)
for x in (-W/2,0):
    span(white,x+.2,x+W/2-.2,8.5,H-.3,D/2-1.8,D/2,True)
save(tall,"entry-tall","門邊洗白高櫃（雙門）",kind="storage")


def clipped(points,x0,x1,z0,z1):
    # Convex (x, z) outline cut to a rectangle; empty when nothing useful is left.
    for axis,limit,keep in ((0,x0,1),(0,x1,-1),(1,z0,1),(1,z1,-1)):
        out=[]
        for a,b in zip(points,points[1:]+points[:1]):
            inside=(a[axis]-limit)*keep>=0
            if inside:
                out.append(a)
            if inside!=((b[axis]-limit)*keep>=0):
                t=(limit-a[axis])/(b[axis]-a[axis])
                out.append(tuple(u+(v-u)*t for u,v in zip(a,b)))
        points=[p for i,p in enumerate(out) if hypot(p[0]-out[i-1][0],p[1]-out[i-1][1])>.05]
        if len(points)<3:
            return []
    area=sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(points,points[1:]+points[:1]))/2
    return points if abs(area)>1 else []


def shrunk(points,gap):
    cx,cz=[sum(axis)/len(points) for axis in zip(*points)]
    return [(x+(cx-x)*gap/hypot(cx-x,cz-z),z+(cz-z)*gap/hypot(cx-x,cz-z)) for x,z in points]


# Hexagon floor for the entrance, about 143 x 200, laid like a rug. Three edges are straight for
# the walls; the +X edge steps in and out where it meets the white floor tiles.
import random
floor=Model(pack)
shades=[finish(floor,"淺灰石紋磚","stone",.42)]
for label,tint in (("中灰磚",(.56,.56,.56)),("米色磚",(.86,.77,.64)),("深灰磚",(.17,.17,.18))):
    shades.append(floor.material(label,tint,.45,"stone"))
    group_tiles[id(shades[-1])]=1.2
grout=plain(floor,"填縫",(.5,.49,.47),.9)
rng=random.Random(315)
W,D,SIDE=140,200,11
row=SIDE*3**.5
for column in range(-1,int(W/(1.5*SIDE))+2):
    for line in range(-1,int(D/row)+2):
        x=-W/2+column*1.5*SIDE
        z=-D/2+(line+.5*(column%2))*row
        # Only the outermost column has gaps, so no tile is left on its own.
        if x>W/2+1 or (x>W/2-1.2*SIDE and rng.random()<.5):
            continue
        corners=[(x+SIDE*cos(i*tau/6),z+SIDE*sin(i*tau/6)) for i in range(6)]
        pieces=[]
        pick=rng.random()
        if pick<.17:                               # three rhombi read as a cube
            for i,shade in zip((0,2,4),(3,1,0)):
                pieces.append((shade,shrunk([(x,z),corners[i],corners[i+1],corners[(i+2)%6]],.22)))
        else:
            shade=0 if pick<.68 else 1 if pick<.82 else 2 if pick<.91 else 3
            pieces.append((shade,shrunk(corners,.25)))
        outline=clipped(corners,-W/2,W,-D/2,D/2)
        if outline:
            plate(grout,outline,0,.55)
        for shade,points in pieces:
            points=clipped(points,-W/2,W,-D/2,D/2)
            if points:
                plate(shades[shade],points,.5,.3)
save(floor,"hex-floor","玄關六角拼花地磚",kind="rug")
pack.write("Dining")
