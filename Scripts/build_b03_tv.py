"""Run after build_b03_maps.ps1. Dimensions in cm, front faces +Z."""
import math
from b03_model import Pack, Model, panel

pack = Pack("b03-tv","1.0.1","客廳電視區")
wall = Model(pack)
panel(wall.material("暖灰白微水泥", (1,1,1), .72, "cement"),0,0,0,165,145,15,.5,24)
wall.save("b03-arc","B03 左上圓弧電視牆",(165,145,15))

unit = Model(pack)
top = unit.material("橡木檯面",(1,1,1),.46,"oak")
body = unit.material("橡木櫃體",(.96,.94,.91),.54,"oak")
doors = unit.material("暖白門片",(.86,.82,.75),.38)
inside = unit.material("開放格背板",(.81,.76,.68),.53,"oak")
panel(top,0,27.5,0,175,2.5,40,.55)
panel(body,0,0,-.2,174.6,2,39.6)
for x in (-86.3,19.3,86.3):
    panel(body,x,2,-1.1 if x<80 else -.2,2,25.5,37.8 if x<80 else 39.6)
panel(inside,52.8,2,-19.4,65,25.5,1.2)
panel(body,-33.5,2,-19.4,103.6,25.5,1.2)
for x in (-59.9,-7.1):
    panel(doors,x,2.2,18.8,52.5,25.1,1.8)
unit.save("b03-console","B03 雙色電視櫃",(175,30,40))

tv = Model(pack)
frame = tv.material("石墨黑邊框",(.043,.044,.046),.29,metal=.78)
screen = tv.material("螢幕玻璃",(.009,.0085,.008),.075)
rear = tv.material("背蓋",(.016,.016,.017),.68)
panel(rear,0,8,-.95,93,51,3.1,2.6)
panel(frame,0,0,1.475,123,71,1.75,.65)
width = 55*2.54/math.hypot(16,9)*16
panel(screen,0,1.65,2.425,width,width*9/16,.15,.22)
panel(rear,0,.3,2.415,4,.5,.13,.12)
tv.save("b03-tv55","B03 55 吋薄型電視",(123,71,5),52)

pack.write("TV")
