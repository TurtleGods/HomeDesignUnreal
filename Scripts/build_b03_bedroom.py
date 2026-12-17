"""B03 master bedroom objects, as their own pack. Centimetres, Y up, +Z front.

Reuses colour maps already baked for the other B03 packs (run their build_b03_maps.ps1 steps first).
Sizes are estimated from the bedroom renders against the 60 cm wardrobe depth and the 80 cm door.
Run with: uv run python Scripts/build_b03_bedroom.py
"""
from math import sin, cos, pi, tau, hypot, radians
import hashlib
import shutil
from b03_model import Model, Pack, saved

pack = Pack("b03-bedroom", "1.3.0", "主臥室")
pack.maps.mkdir(parents=True, exist_ok=True)
for folder, keys in (("b03-tv", ("oak", "cement", "lacquer")), ("b03-living", ("linen",)), ("b03-window", ("abswhite",)),
                     ("b03-lighting", ("porcelain", "champagne")), ("b03-dining", ("leather",))):
    for key in keys:
        shutil.copyfile(saved/"Materials"/folder/f"{key}_Color.png", pack.maps/f"{key}_Color.png")


# ---------- geometry helpers ----------
def sub(a, b): return tuple(p-q for p, q in zip(a, b))
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def dot(a, b): return sum(p*q for p, q in zip(a, b))
def unit(a):
    length = hypot(*a)
    return tuple(p/length for p in a) if length > 1e-12 else None


def tri(group, a, b, c):
    """a, b, c are (position cm, normal, uv); wound to agree with the normals."""
    n = cross(sub(b[0], a[0]), sub(c[0], a[0]))
    if hypot(*n) < 1e-10:
        return
    if dot(n, tuple(map(sum, zip(a[1], b[1], c[1])))) < 0:
        b, c = c, b
    group.extend((tuple(v/100 for v in p), nrm, uv) for p, nrm, uv in (a, b, c))


def flat(group, points, tile=1.8, grain="h"):
    """A flat convex polygon, textured by its position so neighbouring boards share one grain."""
    n = unit(cross(sub(points[1], points[0]), sub(points[2], points[0])))
    axis = max(range(3), key=lambda i: abs(n[i]))
    def vertex(p):
        u, v = [(p[2], p[1]), (p[0], p[2]), (p[0], p[1])][axis]
        u, v = u/100/tile, -v/100/tile
        return (p, n, (v, u) if grain == "v" else (u, v))
    for i in range(1, len(points)-1):
        tri(group, vertex(points[0]), vertex(points[i]), vertex(points[i+1]))


def box(group, x0, x1, y0, y1, z0, z1, tile=1.8, bevel=.15, grain="h"):
    """A board with eased edges: six faces, twelve chamfers, eight corners, all flat shaded."""
    lo, hi = (x0, y0, z0), (x1, y1, z1)
    b = min(bevel, *(abs(h-l)/3 for l, h in zip(lo, hi)))
    def corner(signs, flush):
        # The corner point lying on the face of axis `flush`.
        return tuple((hi[k] if s > 0 else lo[k]) - (0 if k == flush else s*b) for k, s in enumerate(signs))
    def facing(points, outward):
        n = cross(sub(points[1], points[0]), sub(points[2], points[0]))
        flat(group, points if dot(n, outward) > 0 else points[::-1], tile, grain)
    for k in range(3):
        i, j = (k+1) % 3, (k+2) % 3
        for s in (-1, 1):
            quad = []
            for si, sj in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                signs = [0, 0, 0]
                signs[k], signs[i], signs[j] = s, si, sj
                quad.append(corner(signs, k))
            out = [0, 0, 0]
            out[k] = s
            facing(quad, out)
    for k in range(3):       # the chamfer along axis k joins faces i and j
        i, j = (k+1) % 3, (k+2) % 3
        for si in (-1, 1):
            for sj in (-1, 1):
                quad = []
                for flush, order in ((i, (-1, 1)), (j, (1, -1))):
                    for sk in order:
                        signs = [0, 0, 0]
                        signs[k], signs[i], signs[j] = sk, si, sj
                        quad.append(corner(signs, flush))
                out = [0, 0, 0]
                out[i], out[j] = si, sj
                facing(quad, out)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                facing([corner((sx, sy, sz), k) for k in range(3)], (sx, sy, sz))


def rrect(w, d, r, n=8):
    """Rounded rectangle outline, anticlockwise."""
    r = max(.01, min(r, w/2-.01, d/2-.01))
    points = []
    for k, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for s in range(n+1):
            t = (k+s/n)*pi/2
            points.append((sx*(w/2-r)+r*cos(t), sy*(d/2-r)+r*sin(t)))
    return points


def circle(r, n=32):
    return [(r*cos(i*tau/n), r*sin(i*tau/n)) for i in range(n)]


def level(outline, y, cx=0, cz=0):
    return [(cx+a, y, cz-b) for a, b in outline]


def loft(group, rings, tile=1.8, inside=False, caps=(True, True), grain="h"):
    """Skin closed rings of equal count with smooth normals; optional flat end caps."""
    m, n = len(rings), len(rings[0])
    centres = [tuple(sum(axis)/n for axis in zip(*ring)) for ring in rings]
    raw = [[cross(sub(rings[j][(i+1) % n], rings[j][i-1]), sub(rings[min(j+1, m-1)][i], rings[max(j-1, 0)][i]))
            for i in range(n)] for j in range(m)]
    sign = 1 if sum(dot(raw[j][i], sub(rings[j][i], centres[j])) for j in range(m) for i in range(n)) >= 0 else -1
    if inside:
        sign = -sign
    def normal(j, i):
        v = unit(tuple(sign*k for k in raw[j][i]))
        return v or unit(tuple(sign*k for k in sub(rings[j][i], centres[j]))) or (0, 1, 0)
    along = [0]
    for j in range(1, m):
        along.append(along[-1]+sum(hypot(*sub(a, b)) for a, b in zip(rings[j], rings[j-1]))/n)
    def row(j):
        around, out = 0, []
        for i in range(n+1):
            u, v = around/100/tile, -along[j]/100/tile
            out.append((rings[j][i % n], normal(j, i % n), (v, u) if grain == "v" else (u, v)))
            around += hypot(*sub(rings[j][(i+1) % n], rings[j][i % n]))
        return out
    rows = [row(j) for j in range(m)]
    for a, b in zip(rows, rows[1:]):
        for i in range(n):
            tri(group, a[i], a[i+1], b[i+1])
            tri(group, a[i], b[i+1], b[i])
    for end, on in zip((0, m-1), caps):
        if not on or m < 2:
            continue
        out = unit(sub(centres[end], centres[1] if end == 0 else centres[m-2])) or (0, 1, 0)
        if inside:
            out = tuple(-k for k in out)
        ring = rings[end]
        probe = cross(sub(ring[n//3], ring[0]), sub(ring[2*n//3], ring[0]))
        flat(group, ring if dot(probe, out) > 0 else ring[::-1], tile, grain)


def prism(group, outline, y0, y1, cx=0, cz=0, tile=1.8, ease=.12):
    """Upright extrusion with eased top and bottom edges."""
    w = max(a for a, _ in outline)-min(a for a, _ in outline)
    d = max(b for _, b in outline)-min(b for _, b in outline)
    def at(y, inset):
        return [(cx+a*(1-2*inset/w), y, cz-b*(1-2*inset/d)) for a, b in outline]
    ease = min(ease, (y1-y0)/3)
    loft(group, [at(y0, ease), at(y0+ease, 0), at(y1-ease, 0), at(y1, ease)], tile)


def turned(group, profile, cx=0, cz=0, n=32, tile=1.8, caps=(True, True)):
    """Lathe: profile is a list of (radius, y)."""
    loft(group, [level(circle(max(r, .001), n), y, cx, cz) for r, y in profile], tile, caps=caps)


def place(group, temp, yaw=0, dx=0, dy=0, dz=0):
    """Move a piece built at the origin (its positions are already in metres)."""
    c, s = cos(yaw), sin(yaw)
    for (x, y, z), (a, b, e), uv in temp:
        group.append(((x*c+z*s+dx/100, y+dy/100, -x*s+z*c+dz/100), (a*c+e*s, b, -a*s+e*c), uv))


# ---------- 微水泥床頭牆 ----------
wall = Model(pack)
box(wall.material("暖灰白微水泥", (1, .975, .93), .82, "cement"), -166, 166, 0, 285, -.6, .6, bevel=.1)
wall.save("b03-bed-wall", "B03 主臥室微水泥床頭牆 332 cm", (332, 285, 1.2))


# ---------- 橡木化妝桌 ----------
vanity = Model(pack)
oak = vanity.material("橡木桌面與抽屜", (1, 1, 1), .5, "oak")
white = vanity.material("暖白側板", (1, 1, 1), .42, "lacquer")
shadow = vanity.material("陰影縫", (.1, .085, .07), .9)
foot = vanity.material("調整腳", (.05, .05, .05), .5)
box(oak, -50, 50, 72.6, 75, -22.5, 22.5, bevel=.25)                 # 桌面板，四邊倒角
box(oak, -49.4, 49.4, 60, 72.6, -22, 20.6, bevel=.1)                # 抽屜箱體
box(shadow, -49.2, 49.2, 60.2, 72.6, 20.6, 20.9, bevel=.02)         # 抽屜四周與上緣取手槽的陰影
for x0, x1 in ((-49.1, -.2), (.2, 49.1)):
    box(oak, x0, x1, 60.4, 70.9, 20.9, 22.4, bevel=.18)             # 兩片抽屜面板，上緣留 1.7 cm 取手槽
    box(oak, x0+.6, x1-.6, 70.9, 71.5, 20.9, 21.5, bevel=.1)        # 取手槽內的指扣條
for x0, x1 in ((-49.4, -47), (47, 49.4)):
    box(white, x0, x1, .8, 60, -21.6, 21.6, bevel=.2)               # 落地側板
    for z in (-17, 17):
        turned(foot, [(1.3, 0), (1.3, .5), (.6, .5), (.6, .8)], (x0+x1)/2, z, 16)
box(white, -47, 47, 36, 60, -21.2, -19.4, bevel=.15)                # 背板
box(shadow, -47, 47, 59.6, 60, -19.4, 21.4, bevel=.02)              # 抽屜箱與側板之間的退縮縫
vanity.save("b03-vanity", "B03 橡木化妝桌 100 cm", (100, 75, 45), kind="table", support_surface_height_m=.75)


# ---------- 化妝桌小物 ----------
props = Model(pack)
china = props.material("米白陶瓷", (1, 1, 1), .35, "porcelain")
brass = props.material("香檳金蓋", (1, 1, 1), .3, "champagne", .8)
wood = props.material("橡木刷柄", (1, 1, 1), .5, "oak")
hair = props.material("深色刷毛", (.16, .12, .1), .95)
glass = props.material("霧面玻璃瓶", (.74, .68, .6), .2)
tray = props.material("皮革托盤", (.62, .5, .38), .6, "leather")
loft(tray, [level(rrect(30, 14, 2.2), y) for y in (0, .9)], .4)
loft(tray, [level(rrect(30-2*i, 14-2*i, 2.2-i), y) for i, y in ((.5, .9), (.5, .45))], .4, inside=True, caps=(False, True))
turned(china, [(2.7, .45), (3.1, .8), (3.4, 9.5), (3.25, 9.5), (2.95, 1.6)], -10.5, -1.5, 28, .16, caps=(True, False))   # 刷具筒
turned(hair, [(2.9, 1.6), (2.9, 1.61)], -10.5, -1.5, 20, caps=(False, True))
for k, (lean, yaw, tall, r) in enumerate(((.13, .4, 17.5, .95), (.2, 2.2, 15.5, .7), (.1, 3.9, 16.5, .55), (.24, 5.3, 14, .8))):
    def tilt(points, lean=lean):
        return [(x+y*lean, y, z) for x, y, z in points]
    at = (-10.5+.9*cos(k*1.7), 1.6, -1.5+.9*sin(k*1.7))
    piece = []
    loft(piece, [tilt(level(circle(q, 10), y)) for q, y in ((.32, 0), (.38, tall*.55), (.3, tall*.6))], .5, grain="v")
    place(wood, piece, yaw, *at)
    piece = []
    loft(piece, [tilt(level(circle(q, 10), y)) for q, y in ((.3, tall*.6), (r, tall*.78), (r*.9, tall*.93), (.12, tall))])
    place(hair, piece, yaw, *at)
turned(china, [(3.1, .45), (3.7, .9), (4, 9), (3.8, 9), (3.5, 1.6)], 8.5, 0, 32, .16, caps=(True, False))               # 馬克杯
turned(china, [(3.5, 1.6), (3.5, 1.61)], 8.5, 0, 24, .16, caps=(False, True))
handle = []
for step in range(13):
    a = radians(-78+13*step)
    centre = (3.5+2.4*cos(a), 4.9+2.9*sin(a))
    handle.append([(centre[0]+.48*cos(p)*cos(a), centre[1]+.48*cos(p)*sin(a), .62*sin(p)) for p in (i*tau/10 for i in range(10))])
piece = []
loft(piece, handle, .16, caps=(False, False))
place(china, piece, -1.0, 8.5, 0, 0)
for x, z, r, h in ((-2.5, 2.2, 2.6, 3.2), (2.6, -2.6, 2, 4.4)):                                                          # 兩罐保養品
    turned(china, [(r-.3, .45), (r, .75), (r, h)], x, z, 28, .16)
    turned(brass, [(r+.12, h), (r+.12, h+1.1), (r-.2, h+1.35)], x, z, 28, .25)
prism(glass, rrect(3.6, 2.2, .5, 5), .45, 7.2, 13.2, -3, ease=.2)                                                         # 香水瓶
turned(brass, [(.75, 7.2), (.75, 9.4), (.55, 9.6)], 13.2, -3, 16, .25)
props.save("b03-vanity-set", "B03 化妝桌小物組", (30, 19.2, 14), 75, rests_on_surfaces=True)


# ---------- 南瓜圓凳 ----------
# The reference has one continuous upholstered shell. Eight restrained panel seams
# continue from the almost flat crown down the soft cylindrical side.
stool = Model(pack)
cloth = stool.material("米白織布", (1, .965, .9), .92, "linen")
knob = stool.material("中央收布鈕扣", (.96, .93, .87), .92, "linen")
glide = stool.material("底部止滑墊", (.2, .19, .18), .8)
# A rounded drum, with the greatest diameter below the shoulder. The crown rises
# gently toward the centre rather than ending in a pointed pumpkin top.
keys = [(16.9, .7), (18.8, 1.4), (19.9, 2.8), (20.5, 5.5), (20.85, 11),
        (20.95, 19), (20.8, 27), (20.6, 32.5), (20.3, 35), (19.7, 37),
        (18.4, 38.7), (16.1, 40), (12.6, 40.9), (8.3, 41.4),
        (4.1, 41.55), (1.0, 41.45)]
profile = []
for (r0, y0), (r1, y1) in zip(keys, keys[1:]):
    profile += [(r0+(r1-r0)*s/4, y0+(y1-y0)*s/4) for s in range(4)]
profile.append(keys[-1])
cols, panels = 192, 8
rings = []
for body, y in profile:
    ring = []
    crown = max(0, min(1, (y-35)/5))
    lower_fade = max(0, min(1, (y-1.5)/3))
    centre_fade = max(0, min(1, (body-1.0)/6))
    for i in range(cols):
        a = i/cols*tau
        # The radial groove is a narrow depression in the fabric, not a raised
        # tube. A very slight fullness between seams keeps the body upholstered.
        seam = 1/(1+(sin(panels*a/2)/.11)**4)
        fullness = .055*cos(panels*a)
        r = body + fullness*lower_fade - .13*seam*lower_fade
        h = y - .22*seam*crown*centre_fade
        ring.append((r*cos(a), h, -r*sin(a)))
    rings.append(ring)
loft(cloth, rings, .42, grain="v", caps=(True, False))
turned(knob, [(1.25, 41.35), (1.15, 41.55), (.8, 41.7), (.2, 41.72)], n=32, tile=.42, caps=(False, True))
turned(glide, [(16.0, 0), (16.6, .3), (16.6, .85)], n=64, caps=(True, False))
stool.save("b03-pouf", "B03 米白南瓜圓凳 42 cm", (42, 42, 42), kind="chair", seat_height_ratio=1,
           seat_back_ratio=-.5, seat_depth_ratio=1, seat_width_ratio=.9)


# ---------- 灰框床頭櫃 ----------
night = Model(pack)
steel = night.material("淺灰烤漆鋼板", (.66, .66, .665), .4, None, .3)
shelf = night.material("橡木層板", (1, 1, 1), .5, "oak")
bin_ = night.material("米灰布收納盒", (.93, .88, .8), .92, "linen")
hem = night.material("收納盒滾邊", (.72, .66, .58), .92, "linen")
tab = night.material("皮革拉環", (.5, .36, .24), .6, "leather")
rivet = night.material("香檳金鉚釘", (1, 1, 1), .3, "champagne", .8)
rubber = night.material("腳墊", (.07, .07, .07), .7)


def upright(outline, z):                    # 外框斷面在 XY，沿 Z 擠出
    return [(a, 25.6+b, z) for a, b in outline]


outer, inner = rrect(45, 48.8, 2.4), rrect(43.4, 47.2, 1.6)
loft(steel, [upright(outer, z) for z in (-19, 19)], caps=(True, False))
loft(steel, [upright(inner, z) for z in (-18.2, 19)], inside=True, caps=(True, False))
front_o, front_i = upright(outer, 19), upright(inner, 19)
for i in range(len(outer)):                 # 前緣一圈鋼板厚度
    j = (i+1) % len(outer)
    flat(steel, [front_o[i], front_o[j], front_i[j], front_i[i]])
box(steel, -21.7, 21.7, 26.6, 27.4, -18.2, 18.4, bevel=.08)        # 中層鋼板
box(steel, -21.7, 21.7, 27.4, 29, 17.6, 18.4, bevel=.08)           # 前緣擋條
box(shelf, -21.3, 21.3, 27.4, 28.5, -18, 17.6, bevel=.12)          # 橡木襯板
for s in (-1, 1):
    x = s*10.75
    loft(bin_, [level(rrect(20.3-2*i, 34-2*i, 1.8-i*.5), y, x, .6) for i, y in ((.5, 2.2), (0, 2.8), (0, 23.6))], .42, caps=(True, False))
    loft(hem, [level(rrect(20.7, 34.4, 2), y, x, .6) for y in (23.2, 25.1)], .42, caps=(False, False))
    loft(hem, [level(rrect(20.7-2*i, 34.4-2*i, 2-i), y, x, .6) for i, y in ((0, 25.1), (.7, 25.1), (.7, 24.2))], .42, caps=(False, False))
    loft(bin_, [level(rrect(19.3, 33, 1.4), y, x, .6) for y in (24.2, 24.21)], .42, inside=True, caps=(False, True))  # 盒內布面
    box(tab, x-1.5, x+1.5, 13.5, 19.5, 17.6, 18.05, .4, .12)       # 皮革拉環
    box(tab, x-1.5, x+1.5, 19.2, 20.3, 17.6, 18.5, .4, .15)
    piece = []
    loft(piece, [[(r*cos(a), r*sin(a), z) for a in (i*tau/12 for i in range(12))] for r, z in ((.45, 0), (.45, .2), (.25, .3))], .25, caps=(False, True))
    place(rivet, piece, 0, x, 17.2, 18.05)
    for z in (-15, 15):
        turned(rubber, [(1.4, 0), (1.4, 1.2)], s*18, z, 16)
night.save("b03-nightstand", "B03 灰框床頭櫃 45 cm", (45, 50, 38), kind="table", support_surface_height_m=.5)


# ---------- 床頭書 ----------
books = Model(pack)
dark = books.material("炭灰書封", (.13, .13, .14), .75)
pages = books.material("書頁", (.93, .9, .83), .9)
label = books.material("燙印書名", (.82, .8, .74), .6)
kraft = books.material("米色書封", (.8, .72, .6), .85, "linen")


def book(cover, w, t, d, yaw, y, titles):
    piece = []
    box(piece, -w/2, w/2, 0, .28, -d/2, d/2, .42, .08)                      # 封底
    box(piece, -w/2, w/2, t-.28, t, -d/2, d/2, .42, .08)                    # 封面
    box(piece, -w/2, -w/2+.3, 0, t, -d/2, d/2, .42, .1)                     # 書背
    place(cover, piece, yaw, 0, y)
    piece = []
    box(piece, -w/2+.3, w/2-.35, .28, t-.28, -d/2+.3, d/2-.3, bevel=.03)
    place(pages, piece, yaw, 0, y)
    piece = []
    for x0, x1, z0, z1 in titles:
        box(piece, x0, x1, t, t+.03, z0, z1, bevel=.005)
    place(label, piece, yaw, 0, y)


book(dark, 24, 3, 17, 0, 0, ((-7, 7, -4.6, -2.2), (-5, 5, -1.2, -.5), (-3, 3, 5.2, 5.7)))
book(kraft, 21, 2.3, 14.5, .3, 3, ((-6, 6, -1, .8),))
book(dark, 17, 1.8, 12, -.16, 5.3, ((-5.5, 5.5, -3.2, -1.2), (-4, 4, -.2, .4)))
books.save("b03-books", "B03 床頭書三本", (24.3, 7.1, 20), 50, rests_on_surfaces=True)


# ---------- 白色除濕機 ----------
dry = Model(pack)
shell = dry.material("柔白機身", (1, 1, 1), .38, "abswhite")
dim = dry.material("深灰格柵底與縫線", (.09, .09, .1), .8)
gloss = dry.material("黑色操作面板", (.03, .03, .035), .12)
key = dry.material("淺灰按鍵", (.78, .78, .78), .4)
lamp = dry.material("顯示幕", (.35, .6, .55), .3)
tank = dry.material("水位視窗", (.55, .66, .7), .15)
wheel = dry.material("腳輪", (.12, .12, .12), .6)


def body(y, inset):
    return level(rrect(30-2*inset, 20-2*inset, 3.4-inset*.6, 10), y)


loft(shell, [body(3, 1), body(3.8, 0), body(52.4, 0), body(54, .35), body(54.7, 1), body(55, 2.2)], .5)
for y in (22, 46.4):                                                  # 水箱與上蓋的分模線
    loft(dim, [level(rrect(30.06, 20.06, 3.43, 10), v) for v in (y, y+.16)], caps=(False, False))
box(dim, -11.2, 11.2, 31, 44, 9.96, 10.04, bevel=.01)                 # 出風口凹槽
for n in range(8):                                                    # 八片導風葉片，略為下傾
    y = 31.7+n*1.55
    flat(shell, [(-11, y, 10.05), (11, y, 10.05), (11, y+.9, 10.55), (-11, y+.9, 10.55)], .5)
    flat(shell, [(-11, y+.9, 10.55), (11, y+.9, 10.55), (11, y+1.05, 10.05), (-11, y+1.05, 10.05)], .5)
for x in (-11.2, -3.75, 3.25, 10.7):                                  # 葉片的直肋與邊框
    box(shell, x, x+.5, 31, 44, 10.04, 10.6, .5, .05)
box(dim, 8.45, 10.55, 7.85, 19.15, 9.95, 10.02, bevel=.01)            # 水位視窗
box(tank, 8.6, 10.4, 8, 19, 9.97, 10.05, bevel=.02)
box(dim, -6, 6, 20.2, 21.2, 9.95, 10.3, bevel=.1)                     # 水箱扣手
prism(gloss, rrect(21, 6.4, 1.2, 6), 54.95, 55.12, 0, 2.6, ease=.04)  # 上方操作面板
box(lamp, -8.6, -4.2, 55.12, 55.16, 1.4, 3.8, bevel=.005)
for n in range(4):
    turned(key, [(.75, 55.12), (.75, 55.24), (.55, 55.3)], -1.2+n*3, 2.6, 14)
box(dim, -8, 8, 54.9, 55.06, -6.6, -4.2, bevel=.02)                   # 提把凹槽
box(shell, -7.4, 7.4, 54.95, 55.2, -5.9, -4.9, .5, .1)
for sx in (-1, 1):
    for sz in (-1, 1):
        piece = []
        loft(piece, [[(x, 1.5+1.5*cos(a), 1.5*sin(a)) for a in (i*tau/16 for i in range(16))] for x in (-.75, .75)])
        place(wheel, piece, 0, sx*11, 0, sz*6.4)
        turned(wheel, [(.6, 2.6), (.6, 3.4)], sx*11, sz*6.4, 10)
dry.save("b03-dehumidifier", "B03 白色除濕機 30 cm", (30, 55, 20.6))

pack.write("Bedroom")
zip_path = saved/"Release"/f"Homeform-B03-Bedroom-{pack.catalog['version']}.zip"
(saved/"Release"/(zip_path.name+".sha256")).write_text(hashlib.sha256(zip_path.read_bytes()).hexdigest()+"  "+zip_path.name+"\n")
print(zip_path, len(pack.catalog["models"]))
