"""Run build_b03_maps.ps1 -Lighting first. Y up, units cm."""
from math import cos, sin, tau
from b03_model import Model, Pack, panel, face

pack = Pack("b03-lighting","1.0.0","照明與擺飾")


def finish(model,name,key,rough,metal=0):
    return model.material(name,(1,1,1),rough,key,metal)


def diffuser(model):
    group=finish(model,"乳白擴散罩","opal",.36)
    model.doc["materials"][-1]["emissiveFactor"]=[1,.8,.55]
    return group


def loft(group,rings,closed=False):
    for a,b in zip(rings,rings[1:]+(rings[:1] if closed else [])):
        for i in range(len(a)):
            face(group,a[i-1],a[i],b[i],b[i-1])
    if not closed:
        for ring in [rings[0][::-1],rings[-1]]:
            center=tuple(sum(axis)/len(axis) for axis in zip(*ring))
            for i in range(len(ring)):
                face(group,center,ring[i-1],ring[i])


def turn(group,profile,closed=False):
    loft(group,[[(r*cos(i*tau/48),y,-r*sin(i*tau/48)) for i in range(48)]
                for r,y in profile],closed)


def save(model,key,name,size,**props):
    # Scale projected UVs to each finish's physical tile size.
    for group,mat in zip(model.groups,model.doc["materials"]):
        tex=mat["pbrMetallicRoughness"].get("baseColorTexture")
        if not tex:
            continue
        tile=tiles[list(model.maps)[tex["index"]]]
        for i,(pos,n,(u,v)) in enumerate(group):
            group[i]=(pos,n,((u-.5)*1.8/tile,(v-.5)*1.8/tile))
    model.save("b03-"+key,"B03 "+name,size,**props)


tiles=dict(chalk=.8,opal=.2,champagne=.25,porcelain=.16,basalt=.3,sage=.12,earth=.1)
spot=Model(pack)
turn(finish(spot,"霧白外環","chalk",.77),
     [(5.35,0),(5.5,.15),(5.5,.55),(5.35,.7),(4.6,.7),(4.6,1.8),(4.25,1.8),(4.25,.2),(4.45,0)],True)
turn(finish(spot,"香檳金反射環","champagne",.32,.68),
     [(4.25,.2),(4.25,1.5),(3.65,1.5),(3.65,1.05),(4.14,.2)],True)
turn(diffuser(spot),[(3.55,.96),(3.65,1.05),(3.65,1.27)])
save(spot,"downlight","暖白圓形崁燈",(11,1.8,11),kind="lamp",elevation=298.2,ceiling_offset_m=0,
     light=dict(enabled=True,kind="spot",lumens=650,range_m=4.5,color_temperature_kelvin=3000,
                spot_angle_degrees=42,position_ratio=[0,0,0],offset_m=[0,-.015,0],aim=[0,-1,0]))

cove=Model(pack)
shell=finish(cove,"暖白槽體","chalk",.77)
panel(shell,0,0,0,240,1.6,16,.22)
panel(shell,0,1.6,7.2,240,6.4,1.6,.24)
panel(shell,0,1.6,-7.2,240,4.4,1.6,.18)
for x in (-119.2,119.2):
    panel(shell,x,1.6,0,1.6,4.4,12.8,.16)
panel(finish(cove,"燈條底座","champagne",.32,.6),0,1.6,0,236,1,4,.18)
panel(diffuser(cove),0,2.6,0,235,.55,3.4,.2)
# Slight tilt sets yaw for the rect light's long axis along the shelf.
save(cove,"uplight","上照式間接燈槽",(240,8,16),kind="lamp",elevation=272,ceiling_offset_m=.20,
     light=dict(enabled=True,line=True,lumens=680,range_m=2.8,color_temperature_kelvin=3000,
                position_ratio=[0,1,0],offset_m=[0,.01,0],aim=[0,1,.001]))

decor=dict(elevation=30,rests_on_surfaces=True)
tray=Model(pack)
stone=finish(tray,"炭灰石盤","basalt",.67)
def rim(inset,y):
    return [(sx*14+(2-inset)*cos((k+j/8)*tau/4),y,sz*7-(2-inset)*sin((k+j/8)*tau/4))
            for k,(sx,sz) in enumerate(((1,-1),(-1,-1),(-1,1),(1,1))) for j in range(9)]
loft(stone,[rim(.45,0),rim(0,.45),rim(0,2.8),rim(.2,3),rim(.85,3),rim(1,2.8),rim(1,.8)])
save(tray,"tray","圓角炭灰托盤",(32,3,18),kind="table",**decor)

vase=Model(pack)
turn(finish(vase,"斑點陶瓷","porcelain",.41),
     [(3,0),(3.5,.25),(4.55,1.7),(5,3.6),(4.95,5),(4.4,6.6),(3,8),(1.6,8.8),(1.4,9.4),
      (1.4,11.8),(1.25,12),(.98,12),(.93,11.8),(.93,9),(1.3,8)])
save(vase,"bud-vase","米白小口花器",(10,12,10),**decor)

jar=Model(pack)
turn(finish(jar,"陶罐","porcelain",.41),[(3.7,0),(4,.3),(4,9),(3.8,9.2)])
turn(finish(jar,"香檳金腰線","champagne",.32,.72),[(3.9,9.2),(3.9,9.48)])
turn(finish(jar,"陶蓋","porcelain",.41),[(4,9.48),(4,10.65),(3.65,11)])
save(jar,"jar","香檳金飾線陶罐",(8,11,8),**decor)

plant=Model(pack)
turn(finish(plant,"白陶盆","porcelain",.41),[(3.8,0),(4.2,.3),(5.4,3),(6,6),(5.8,8.6),
     (5.5,10),(5.2,10.2),(4.8,10.2),(4.7,9.9),(4.8,8)])
turn(finish(plant,"培養土","earth",.94),[(4.75,8.1),(4.7,9.55)])
leaf=finish(plant,"綠葉","sage",.48)
for count,radius,rise,phase in [(12,7,3.9,0),(9,5,6,.24),(6,2.6,8.6,.58)]:
    for i in range(count):
        a=tau*i/count+phase
        rings=[]
        for j in range(10):
            t=j/9
            width=.025+1.22*sin(t*3.14159265)**.8
            r=radius*t
            y=9.4+rise*(1-(1-t)**1.6)
            ring=[]
            for k in range(8):
                b=k*tau/8
                w=width*cos(b)
                h=width*.25*sin(b)
                ring.append((r*cos(a)-w*sin(a),y+h-.00625*t,r*sin(a)+w*cos(a)))
            rings.append(ring)
        loft(leaf,[ring[::-1] for ring in rings])
save(plant,"succulent","白陶多肉盆栽",(14,18,14),**decor)
pack.write("Lighting")
