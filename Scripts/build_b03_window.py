"""Run after build_b03_maps.ps1 -Window. Centimetres, +Z faces the room."""
from b03_model import Pack, Model, panel

pack = Pack("b03-window","1.0.0","窗側裝潢")


def finish(model, name, texture, roughness, metal=0):
    return model.material(name,(1,1,1),roughness,texture,metal)


def mounted(model,key,name,size,drop):
    model.save("b03-"+key,"B03 "+name,size,300-drop-size[1],ceiling_offset_m=drop/100)


blind=Model(pack)
fabric=finish(blind,"灰褐編織布帶","taupe",.84)
rails=finish(blind,"上下鋁軌","rail",.39,.58)
cord=finish(blind,"拉繩與側線","rail",.61)
panel(rails,0,177,0,275,8,8,.7)
panel(rails,0,0,0,271,3,3,.65)
# Real openings between bands, avoiding unsupported glTF alpha blending.
for i in range(10):
    panel(fabric,0,4+i*18,0,270,10,.16,.07)
for j,((x,y,z),n,uv) in enumerate(fabric):
    fabric[j]=((x,y,z),n,(x/.4,-y/.4))
for x in (-134.9,134.9):
    panel(cord,x,3,0,.3,174,.32,.08)
for x in (135.8,136.9):
    panel(cord,x,64,0,.23,113,.23,.06)
panel(rails,136.35,60,0,1.65,5,1.5,.72)
mounted(blind,"zebra","灰褐調光簾",(275,185,8),49)

box=Model(pack)
fascia=finish(box,"暖白前板","paint",.77)
shell=finish(box,"頂板與封邊","paint",.77)
track=finish(box,"內側固定軌","rail",.39,.58)
# Open bottom and back. The blind's headrail fits inside the cavity.
panel(fascia,0,0,9.1,290,15,1.8,.28)
panel(shell,0,13.2,-.9,290,1.8,18.2,.16)
for x in (-144.1,144.1):
    panel(shell,x,0,-.9,1.8,13.2,18.2,.16)
panel(track,0,11.2,-6,277,2.0,7,.32)
mounted(box,"pelmet","暖白窗簾盒",(290,15,20),45)

ac=Model(pack)
housing=finish(ac,"柔白機身","abswhite",.33)
cover=finish(ac,"弧面前蓋","abswhite",.33)
vent=finish(ac,"進出風格柵","vent",.58)
blade=finish(ac,"導風板","abswhite",.38)
sensor=ac.material("感應窗",(.025,.033,.037),.19)
# Rounded body with upper intake recess and raised ribs.
panel(housing,0,0,-1.5,90,29.45,20,3.1)
panel(vent,0,29.45,-2,78,.18,12,.08)
for i in range(31):
    panel(housing,(i-15)*2.5,29.63,-2,.32,.37,12,.12)
# Roll the cover edges back towards the chassis, preserving smooth normals.
temp=[]
panel(temp,0,6,10,89.5,23.35,3,2.8)
for (x,y,z),(a,b,c),uv in temp:
    u,v=x/.4475,(y-.17675)/.11675
    bend=.010*u**8+.014*v**6
    nx=a+c*.08*u**7/.4475
    ny=b+c*.084*v**5/.11675
    length=(nx*nx+ny*ny+c*c)**.5
    cover.append(((x,y,z-bend),(nx/length,ny/length,c/length),uv))
panel(vent,0,1.3,8.85,81,4.6,.7,1.4)
for i in range(15):
    panel(housing,(i-7)*5.4,1.7,9.48,.23,3.8,.56,.1)
panel(blade,0,1.15,10,80,1.1,2.1,.5)
panel(blade,0,4.7,9.9,79,.46,1.6,.2)
panel(sensor,36,2.75,9.88,4.4,1.25,.32,.52)
mounted(ac,"split-ac","壁掛式冷氣",(90,30,23),9)
pack.write("Window")
