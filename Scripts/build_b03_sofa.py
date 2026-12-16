"""Run bake_sofa.ps1 first. Adds a separate B03 sofa and fabric without replacing existing assets."""
import hashlib,json,zipfile
from math import sin,cos,exp,hypot,tau
from b03_model import Model,Pack,saved,face

pack=Pack("b03-sofa","1.0.0","雙人沙發 · 細織版")
m=Model(pack)
base,seat,back=[m.material(label,(1,1,1),.83,"pebble") for label in ("底座與扶手","雙坐墊","腰線靠背")]
legs=m.material("黑色腳架",(.019,.017,.016),.33,metal=.45)
trim=m.material("同色滾邊",(.63,.63,.66),.82,"pebble")
thread=m.material("明線",(.52,.5,.48),.84)

def norm(v):
    length=hypot(*v)
    return tuple(x/length for x in v)

def cross(a,b):
    x,y,z=a; u,v,w=b
    return (y*w-z*v,z*u-x*w,x*v-y*u)

def diff(a,b):
    return tuple(x-y for x,y in zip(a,b))

def cord(group,path,r,closed=True):
    rings=[]
    for i,p in enumerate(path):
        tangent=norm(diff(path[(i+1)%len(path)] if closed or i+1<len(path) else p,
                          path[i-1] if i or closed else p))
        u=norm(cross(tangent,(0,1,0) if abs(tangent[1])<.93 else (1,0,0)))
        if rings:
            u=norm(cross(cross(tangent,previous),tangent))
        previous=u
        v=cross(tangent,u)
        rings.append([tuple(c+r*(a*cos(j*tau/8)+b*sin(j*tau/8)) for c,a,b in zip(p,u,v)) for j in range(8)])
    for a,b in zip(rings,rings[1:]+(rings[:1] if closed else [])):
        for j in range(8):
            face(group,a[j-1],a[j],b[j],b[j-1])

def pad(group,center,size,power,res,axis=None,side=1,tilt=0):
    half=[v/2 for v in size]
    def point(q):
        k=sum(abs(a)**power for a in q)**(-1/power)
        x,y,z=[a*k*b for a,b in zip(q,half)]
        s=x/half[0]; t=y/half[1]; f=z/half[2]
        if group is back:
            edge=abs(s)
            line=y+1.2+.35*sin(x*.14+side)
            pinch=exp(-(line/1.7)**2)
            z-=max(f,0)**3*(1.85*pinch+edge**5*.56*sin(y*1.55+side*x*.21)*exp(-abs(line)/9))
            x*=1-.009*pinch
            y-=max(t,0)**4*(.65*s*s+.19*(1+sin(x*.29+side))+.5*exp(-((x+side*12)/13)**2))
            z-=tilt*y
        elif group is seat:
            crease=abs(s)**7*sin(z*.93+side*s*6)*.21+abs(f)**7*sin(x*1.38+f*3)*.12
            y+=max(t,0)**3*(crease-.48*exp(-((x-3*side)/21)**2-((z+5)/15)**2))
            z-=max(f,0)**5*.15*(1+sin(.35*x+side+t))
        return tuple(a+b for a,b in zip(center,(x,y,z)))
    def sample(q,u,v,sign):
        p=point(q)
        def deriv(ax):
            r=q.copy(); r[ax]+=.0001
            return diff(point(r),p)
        n=norm(cross(deriv(u),deriv(v)))
        return tuple(c/100 for c in p),tuple(sign*c for c in n),(p[u]/64,-p[v]/64)
    for ax in range(3):
        u,v=(ax+1)%3,(ax+2)%3
        for sign in (-1,1):
            for j in range(res+1):
                row=[]
                for i in range(res+1):
                    q=[0]*3
                    q[ax]=sign; q[u]=sign*(2*i/res-1); q[v]=2*j/res-1
                    row.append(sample(q,u,v,sign))
                if j:
                    for i in range(res):
                        group.extend((prev[i],prev[i+1],row[i+1],prev[i],row[i+1],row[i]))
                prev=row
    if axis is None:return
    path=[]
    for j in range(4):
        for i in range(res):
            q=[0]*3
            q[axis]=side if axis==0 else 1
            q[(axis+1)%3]=(1-2*i/res,-1,-1+2*i/res,1)[j]
            q[(axis+2)%3]=(1,1-2*i/res,-1,-1+2*i/res)[j]
            path.append(point(q))
    cord(trim,path,.125)
    if group is seat:
        for i in range(90):
            x=-.92+i*.0204
            cord(thread,[point([x+.012*t,.73,1]) for t in (0,1)],.043,False)

pad(base,(0,19.5,0),(180,11,86),18,12)
pad(base,(0,42,-39),(180,52,10),12,12)
pad(base,(0,32,-26),(166,20,19),10,12)
for s in (-1,1):
    pad(base,(88*s,38,1),(9,46,84),12,20,0,s)
    pad(seat,(41.7*s,34,11.98),(83.22,18,63.68),12,34,1,s)
    pad(back,(41.7*s,59.4,-23),(83.24,45.8,21),7,38,2,s,.185)
    for z in (-36,36):
        cord(legs,[(84*s,0,z),(84*s,16,z)],1.36,False)

# Match the original ground origin, extents and seat metadata exactly.
groups=m.groups
bounds=[(min(a),max(a)) for a in zip(*(p for g in groups for p,n,uv in g))]
for g in groups:
    for i,(p,n,uv) in enumerate(g):
        g[i]=tuple((x-lo)/(hi-lo)*size+offset for x,(lo,hi),size,offset in zip(p,bounds,(1.85,.82,.88),(-.925,0,-.44))),n,uv
m.save("sofa-woven","B03 細織雙人沙發",(185,82,88),kind="sofa",seat_height_ratio=43/82,
       seat_back_ratio=-11/88,seat_depth_ratio=55/88,seat_width_ratio=166/185)
pack.write("Sofa")
print(sum(len(g)//3 for g in groups),"triangles")

matid="homeform-b03-weave"
folder=saved/"model-packs/.materials"/(matid+"@1.0.0")
folder.mkdir(parents=True,exist_ok=True)
item=dict(Id="pebble",Name="B03 · 霧灰細織布",DefaultSize=.64,NormalDepth=.58,
          RoughnessScale=1,MirrorRepeat=False,SampleRegion=[0,0,1,1],Sha256={})
for key in ["Color","Normal","Roughness"]:
    name="pebble_"+key+".png"
    data=(pack.maps/name).read_bytes()
    (folder/name).write_bytes(data)
    item[key]=name
    item["Sha256"][name]=hashlib.sha256(data).hexdigest()
catalog=dict(Format="homeform-material-pack-v1",Id=matid,Version="1.0.0",Name="B03 · 細織沙發布",Materials=[item])
(folder/"catalog.json").write_text(json.dumps(catalog,ensure_ascii=False,indent=2),encoding="utf8")
with zipfile.ZipFile(saved/"Release/Homeform-B03-Weave-1.0.0.zip","w") as z:
    for f in ["catalog.json",*item["Sha256"]]:
        z.write(folder/f,f)
