"""Build after build_b03_maps.ps1 -Living. Centimetres, Y up, +Z front."""
from math import sin, cos, tau, hypot, exp
from b03_model import Model, Pack, panel, face

pack = Pack("b03-living","1.0.0","沙發休憩區")


def tube(group, rings, caps=True):
    for a,b in zip(rings,rings[1:]):
        for i in range(len(a)):
            face(group,a[i-1],a[i],b[i],b[i-1])
    if caps:
        for ring in (rings[0][::-1],rings[-1]):
            center=tuple(sum(axis)/len(axis) for axis in zip(*ring))
            for i in range(len(ring)):
                face(group,center,ring[i-1],ring[i])


def post(group,x,z,y,h,r,dx=0,dz=0,top=None,n=16):
    def ring(a,b,c,radius):
        return [(a+radius*cos(i*tau/n),b,c-radius*sin(i*tau/n)) for i in range(n)]
    tube(group,[ring(x,y,z,r),ring(x+dx,y+h,z+dz,top or r)])


def disc(group,y,h,r,bevel):
    tube(group,[[(a*cos(t*tau/64),b,-a*sin(t*tau/64)) for t in range(64)]
                for a,b in [(r-bevel,y),(r,y+bevel),(r,y+h-bevel),(r-bevel,y+h)]])


def slab(group,w,d,y,h,r,tile):
    temp=[]
    panel(temp,0,0,0,w,d,h,r)
    for (x,v,z),(a,b,c),uv in temp:
        group.append(((x,y/100+h/200+z,d/200-v),(a,c,-b),(.5+x/tile,.5+(d/200-v)/tile)))


def cushion(group,center,size,power=6,tilt=0,quilt=False,tile=.42,steps=12):
    # Project a subdivided cube onto a superellipsoid; normals follow its gradient.
    def vertex(q):
        scale=sum(abs(a)**power for a in q)**(-1/power)
        x,y,z=[a*scale*b/2 for a,b in zip(q,size)]
        nx,ny,nz=[a*abs(a)**(power-2)/b for a,b in zip(q,size)]
        if quilt and z>0:
            dent=1.1*exp(-(y/1.7)**2)*(2*z/size[2])**4
            z-=dent
            ny-=nz*2*y*dent/1.7**2
        z-=tilt*y
        ny+=tilt*nz
        length=hypot(nx,ny,nz)
        pos=tuple((a+b)/100 for a,b in zip(center,(x,y,z)))
        uv=((x+.52*z)/100/tile+.5,(-y+.72*z)/100/tile+.5)
        return pos,(nx/length,ny/length,nz/length),uv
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


def black(model,name):
    return model.material(name,(1,1,1),.38,"black",.3)


sofa=Model(pack)
base=sofa.material("底座與扶手",(.9,.9,.9),.87,"linen")
seat=sofa.material("雙坐墊",(1,1,1),.87,"linen")
back=sofa.material("腰線靠背",(.97,.97,.97),.87,"linen")
legs=black(sofa,"黑色腳架")
cushion(base,(0,19.5,0),(180,11,86),12)
cushion(base,(0,44,-39),(179,49,10),10)
for s in (-1,1):
    cushion(base,(s*88,38,1),(9,46,84),8)
    cushion(seat,(s*41.7,34,12),(83.1,18,64),8)
    cushion(back,(s*41.7,60,-23),(83.1,44,20),6,.14,True,steps=20)
    for z in (-36,36):
        post(legs,84*s,z,0,16,1.25,top=1.65)
sofa.save("b03-sofa","B03 雙人布沙發",(185,82,88),kind="sofa",seat_height_ratio=43/82,
          seat_back_ratio=-11/88,seat_depth_ratio=55/88,seat_width_ratio=166/185)

for key,title,w,h,d,material in [("check","米白菱格抱枕",45,45,15,"check"),("lumbar","淺灰腰枕",40,30,15,"linen")]:
    pillow=Model(pack)
    fabric=pillow.material("枕套",(1,1,1),.88,material)
    cushion(fabric,(0,h/2,0),(w,h,d),3.3,tile=.45,steps=18)
    # Keep the diamond pattern centred on both broad faces.
    if key=="check":
        for i,((x,y,z),normal,uv) in enumerate(fabric):
            fabric[i]=((x,y,z),normal,(.5+x/.45,1-y/.45))
    pillow.save("b03-"+key,"B03 "+title,(w,h,d),43)

for high in (True,False):
    table=Model(pack)
    w,h=(80,42) if high else (85,34)
    surface=table.material("暖棕木檯面",(1,1,1),.43,"walnut") if high else black(table,"霧黑檯面")
    frame=black(table,"細金屬桌腳")
    slab(surface,w,45,h-3,3,4,.9)
    inset=10 if high else 16
    for s in (-1,1):
        for t in (-1,1):
            post(frame,s*(w/2-4),t*(inset+3),0,h-3,1.15,-s*3,-t*3,1.6)
            if high:
                post(frame,s*(w/2-7),t*inset,h-.04,.04,.85)
    table.save("b03-high" if high else "b03-low","B03 "+("木質高茶几" if high else "霧黑低茶几"),
               (w,h,45),kind="table")

side=Model(pack)
disc(black(side,"圓形桌板"),53.6,1.4,20,.25)
stand=black(side,"斜支柱與圓環腳座")
post(stand,15.8,0,1,52.6,1.25,-8)
# Circular tubular foot.
rings=[]
for i in range(65):
    a=i*tau/64
    rings.append([((15.8+1.1*cos(j*tau/12))*cos(a),1.1+1.1*sin(j*tau/12),
                   (15.8+1.1*cos(j*tau/12))*sin(a)) for j in range(12)])
tube(stand,rings,False)
side.save("b03-side","B03 C 型圓形邊几",(40,55,40),kind="table")

rug=Model(pack)
slab(rug.material("包邊",(.81,.8,.79),.95,"linen"),200,290,0,1.2,2,.42)
slab(rug.material("幾何織面",(1,1,1),.95,"rug"),196,286,1.2,.3,1,1)
rug.save("b03-rug","B03 灰白幾何地毯",(200,1.5,290),kind="rug")
pack.write("Living")
