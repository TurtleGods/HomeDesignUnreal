"""Relational placement. Reads a scene and relations, returns coordinates. Never writes a project.

Lengths are centimetres. X runs right, Z runs down the plan. Rotation is in degrees:
0 faces +Z, 90 faces +X, 180 faces -Z, 270 faces -X. Width lies across the facing direction.
"""
import heapq
import math

import numpy as np

DOOR_CLEAR = 80     # kept free in front of a door
SLIDING_OPEN = 90   # a sliding door may be partly covered if this much of it stays usable
LANE = 70           # width of a reserved passage
CELL = 5            # grid of the passage check
REACH = 5           # cells each side of a walkable centre: 55 cm certainly free, passes any real gap of 65 cm
STRUCTURE = ('wall', 'windowwall', 'column')
DOORS = ('doorway', 'slidingdoor')
SIDES = dict(N=0, W=90, S=180, E=270)   # rotation of a piece whose back is on that side of the zone
FRONT = {0: (0, 1), 90: (1, 0), 180: (0, -1), 270: (-1, 0)}
U = 2               # solver units per centimetre
LEVELS = dict(floor=[0, 60], rug=[0, 2], curtain=[0, 260], wall=[80, 160], overhead=[200, 280])   # cm, when a piece gives no height


def rect(item):
    """Axis-aligned bounds in cm of a scene item, whose own lengths are metres and radians."""
    angle = item.get('Rotation', 0)
    c, s = abs(math.cos(angle)), abs(math.sin(angle))
    w, d = item['Width']*50, item['Depth']*50
    x, z = item.get('X', 0)*100, item.get('Z', 0)*100
    return [round(v, 2) for v in (x-c*w-s*d, z-s*w-c*d, x+c*w+s*d, z+s*w+c*d)]


def _overlap(a, b, slack=0):
    return min(a[2], b[2])-max(a[0], b[0]) > slack and min(a[3], b[3])-max(a[1], b[1]) > slack


def _cover(a, b):
    """How much of rectangle a lies inside b, 0..1."""
    w, d = min(a[2], b[2])-max(a[0], b[0]), min(a[3], b[3])-max(a[1], b[1])
    return max(0, w)*max(0, d)/max(1e-9, (a[2]-a[0])*(a[3]-a[1]))


def _holes(bounds, rects):
    """The parts of the bounding box that no floor rectangle covers."""
    xs = sorted({bounds[0], bounds[2], *(v for r in rects for v in (r[0], r[2]))})
    zs = sorted({bounds[1], bounds[3], *(v for r in rects for v in (r[1], r[3]))})
    holes = []
    for z0, z1 in zip(zs, zs[1:]):
        run = None
        for x0, x1 in zip(xs, xs[1:]):
            mx, mz = (x0+x1)/2, (z0+z1)/2
            if any(r[0] <= mx <= r[2] and r[1] <= mz <= r[3] for r in rects):
                run = None
            elif run:
                run[2] = x1
            else:
                run = [x0, z0, x1, z1]
                holes.append(run)
    return holes


def _edges(r):
    # side, fixed coordinate, range along the edge, outward direction
    return (('N', r[1], r[0], r[2], -1), ('S', r[3], r[0], r[2], 1), ('W', r[0], r[1], r[3], -1), ('E', r[2], r[1], r[3], 1))


def space(items, floors, movable=()):
    """Measure one zone: floor rectangles, wall segments, openings and what already stands in it.

    floors and movable are I ids. Movable items are about to be placed again, so they are not obstacles.
    """
    rects = [rect(items[int(f[1:])-1]) for f in floors]
    # A strip of floor under a door is its threshold, not a place for furniture.
    sills = [rect(i) for i in items if i['Kind'] in DOORS]
    rects = [r for r in rects if not any(_cover(r, s) > .6 for s in sills)] or rects
    bounds = [min(r[0] for r in rects), min(r[1] for r in rects), max(r[2] for r in rects), max(r[3] for r in rects)]
    near = [bounds[0]-30, bounds[1]-30, bounds[2]+30, bounds[3]+30]
    solids, doors, fixed = [], [], []
    for n, item in enumerate(items, 1):
        ref, box, kind = f'I{n}', rect(item), item['Kind']
        if kind == 'floorzone' or ref in movable or not _overlap(box, near):
            continue
        if kind in STRUCTURE:
            solids.append(dict(id=ref, box=box, window=kind == 'windowwall', column=kind == 'column'))
        elif kind in DOORS:
            doors.append(dict(id=ref, box=box, sliding=kind == 'slidingdoor'))
        elif kind not in ('beam', 'ceilingpanel') and _stands(item) and _overlap(box, bounds):
            fixed.append(dict(id=ref, box=box, y=[item.get('Y', 0)*100, (item.get('Y', 0)+item['Height'])*100]))
    walls, openings, gaps, windows = [], [], [], []
    for r in rects:
        for side, at, a, b, out in _edges(r):
            horizontal = side in 'NS'
            def strip(lo, hi, near_cm, far_cm):
                lo_, hi_ = sorted((at+out*near_cm, at+out*far_cm))
                return [lo, lo_, hi, hi_] if horizontal else [lo_, lo, hi_, hi]
            def span(box):
                return (max(a, box[0]), min(b, box[2])) if horizontal else (max(a, box[1]), min(b, box[3]))
            beyond = strip(a, b, 1, 25)
            marks = []
            for other in rects:
                if other is not r and _overlap(other, beyond):
                    marks.append((*span(other), 0, None))
            for d in doors:
                # A door may be drawn just inside the edge of the floor. One that only crosses the edge is on another side.
                if _overlap(d['box'], strip(a, b, -15, 25)) and span(d['box'])[1]-span(d['box'])[0] >= 30:
                    marks.append((*span(d['box']), 1, d))
            for s in solids:
                if _overlap(s['box'], strip(a, b, -2, 25)):
                    marks.append((*span(s['box']), 2 if s['window'] else 3, s))
            cuts = sorted({a, b, *(v for m in marks for v in m[:2] if a < v < b)})
            runs = []
            for lo, hi in zip(cuts, cuts[1:]):
                over = [m for m in marks if m[0] <= lo+.01 and m[1] >= hi-.01]
                kind, source = min(((m[2], m[3]) for m in over), key=lambda t: t[0], default=(4, None))
                glass = hi-lo if kind == 2 else 0
                if kind == 2:
                    if windows and windows[-1]['item'] == source['id'] and windows[-1]['range'][1] == lo:
                        windows[-1]['range'][1] = hi
                    else:
                        windows.append(dict(item=source['id'], side=side, at=at, face=at-out*_inside(source['box'], side, at), range=[lo, hi]))
                kind = 3 if kind == 2 else kind     # a window is still a wall to stand furniture against
                # A wall drawn partly on the floor: furniture stands against its face, not the edge of the floor.
                inset = max((_inside(m[3]['box'], side, at) for m in over if m[2] >= 2), default=0)
                if runs and runs[-1][2] == kind and (kind != 1 or runs[-1][3] is source):
                    runs[-1][1] = hi
                    runs[-1][4] += glass
                    runs[-1][5] = max(runs[-1][5], inset)
                else:
                    runs.append([lo, hi, kind, source, glass, inset])
            for lo, hi, kind, source, glass, inset in runs:
                if kind == 0:
                    continue
                if kind == 1:
                    face = _inside(source['box'], side, at)
                    inward = strip(lo, hi, -face, -face-DOOR_CLEAR)
                    openings.append(dict(item=source['id'], side=side, at=at, face=at-out*face, range=[lo, hi], sliding=source['sliding'], clear=inward))
                elif kind == 4:
                    if hi-lo >= LANE:
                        gaps.append(dict(side=side, at=at, range=[lo, hi]))
                elif hi-lo >= 30:
                    walls.append(dict(side=side, at=at-out*inset, edge=at, range=[lo, hi], windowCm=round(glass)))
    order = {s: n for n, s in enumerate('NESW')}
    walls.sort(key=lambda w: (order[w['side']], w['at'], w['range'][0]))
    openings.sort(key=lambda w: (order[w['side']], w['at'], w['range'][0]))
    # A column that stands into the room has faces of its own: a cabinet can stand with its back on one.
    # They are numbered after the walls of the room, so those keep their ids.
    faces = []
    for s in solids:
        if not s['column']:
            continue
        for r in rects:
            c = [max(s['box'][0], r[0]), max(s['box'][1], r[1]), min(s['box'][2], r[2]), min(s['box'][3], r[3])]
            if c[2]-c[0] < 5 or c[3]-c[1] < 5:
                continue
            # side is where the face stands as seen from the furniture: its north wall is the south face of the column.
            for side, at, lo, hi, probe in (('N', c[3], c[0], c[2], [c[0], c[3]+5, c[2], c[3]+45]), ('S', c[1], c[0], c[2], [c[0], c[1]-45, c[2], c[1]-5]),
                                            ('W', c[2], c[1], c[3], [c[2]+5, c[1], c[2]+45, c[3]]), ('E', c[0], c[1], c[3], [c[0]-45, c[1], c[0]-5, c[3]])):
                inside = any(q[0] <= probe[0]+.1 and q[1] <= probe[1]+.1 and q[2] >= probe[2]-.1 and q[3] >= probe[3]-.1 for q in rects)
                clear = not any(_overlap(o['box'], probe) for o in solids if o is not s)
                known = any(w['side'] == side and abs(w['at']-at) < 2 and w['range'][0] < hi and w['range'][1] > lo for w in walls+faces)
                if hi-lo >= 30 and inside and clear and not known:
                    faces.append(dict(side=side, at=at, edge=at, range=[lo, hi], windowCm=0, column=s['id']))
    faces.sort(key=lambda w: (order[w['side']], w['at'], w['range'][0]))
    walls += faces
    for n, w in enumerate(walls, 1):
        w.update(id=f'W{n}', length=round(w['range'][1]-w['range'][0], 1))
    for n, o in enumerate(openings, 1):
        o['id'] = f'D{n}'
    for n, g in enumerate(gaps, 1):
        g['id'] = f'O{n}'
    windows.sort(key=lambda w: (order[w['side']], w['at'], w['range'][0]))
    for n, g in enumerate(windows, 1):
        g['id'] = f'G{n}'
    return dict(floors=rects, bounds=bounds, holes=_holes(bounds, rects), solids=solids, fixed=fixed,
                walls=walls, openings=openings, open=gaps, windows=windows)


def _inside(box, side, at):
    """How far a wall's body reaches onto the floor from the floor's edge, in cm. Thick intrusions are furniture, not wall."""
    deep = {'N': box[3]-at, 'S': at-box[1], 'W': box[2]-at, 'E': at-box[0]}[side]
    return deep if 0 < deep <= 40 else 0


def _stands(item):
    """Whether an item takes floor space. Rugs, curtains, lamps overhead and things on shelves do not."""
    kind = (item.get('Properties') or {}).get('type', item['Kind'])
    name = item.get('Name', '')+item.get('ModelId', '')
    if kind in ('rug', 'lamp', 'curtain', 'light', 'lightstrip', 'person') or item['Height'] < .08 or item.get('Y', 0) > .3:
        return False
    if '窗簾' in name or 'curtain' in name or 'blind' in name:
        return False
    return item['Depth'] > .16 and item['Width'] > .16


def describe(area):
    """What a model needs to know to name walls and openings. No coordinates of other zones."""
    return dict(
        bounds=[round(v) for v in area['bounds']],
        walls=[dict(id=w['id'], side=w['side'], lengthCm=w['length'], windowCm=w['windowCm']) for w in area['walls']],
        openings=[dict(id=o['id'], side=o['side'], widthCm=round(o['range'][1]-o['range'][0]), sliding=o['sliding']) for o in area['openings']],
        windows=[dict(id=g['id'], side=g['side'], widthCm=round(g['range'][1]-g['range'][0])) for g in area.get('windows', [])],
        open=[dict(id=g['id'], side=g['side'], widthCm=round(g['range'][1]-g['range'][0])) for g in area['open']],
        standing=[f['id'] for f in area['fixed']])


def _listed(value):
    return value if isinstance(value, list) else [value] if value else []


def _solve(area, pieces, lanes, seconds, taken=()):
    from ortools.sat.python import cp_model
    model = cp_model.CpModel()
    bx0, bz0, bx1, bz1 = (round(v*U) for v in area['bounds'])
    walls = {w['id']: w for w in area['walls']}
    # A curtain hangs on the room side of the glass, also where the wall is drawn partly on the floor.
    spans = {w['id']: dict(w, at=w.get('face', w['at'])) for w in area['openings']+area.get('windows', [])}
    anchors = {f['id']: f['box'] for f in area['fixed']+area['solids']}
    for w in area.get('windows', []):
        lo, hi = w['range']
        anchors[w['id']] = [lo, w['at'], hi, w['at']] if w['side'] in 'NS' else [w['at'], lo, w['at'], hi]
    anchors.update({o['id']: o['clear'] for o in area['openings']})
    for w in area['walls']:
        lo, hi = w['range']
        anchors[w['id']] = [lo, w['at'], hi, w['at']] if w['side'] in 'NS' else [w['at'], lo, w['at'], hi]
    names = [p['piece'] for p in pieces]
    if len(set(names)) != len(names) or any(n in anchors for n in names):
        return dict(status='invalid', reason='duplicate piece id')
    P, lits, costs, labels = {}, [], [], []

    def relation(name):
        lit = model.new_bool_var(name)
        lits.append(lit)
        return lit

    def soft(name, expr, weight, limit):
        cost = model.new_int_var(0, limit, name)
        model.add_abs_equality(cost, expr)
        costs.append(weight*cost)
        labels.append((name, cost))

    for p in pieces:
        name = p['piece']
        w, d = (math.ceil(v*U/2) for v in p['size'])
        if not (0 < w <= 20000 and 0 < d <= 20000):
            return dict(status='invalid', reason=name+' size')
        wall = walls.get(p.get('against')) or spans.get(p.get('against'))
        if p.get('against') and not wall:
            return dict(status='invalid', reason=f"{name} against unknown {p['against']}")
        pinned = p.get('fixed')
        if pinned:
            turns = [round(pinned['rotation']) % 360]
        elif wall:
            turns = [SIDES[wall['side']]]
        else:
            turns = [t % 360 for t in _listed(p.get('rotation'))] or [0, 90, 180, 270]
        if any(t not in FRONT for t in turns):
            return dict(status='invalid', reason=name+' rotation')
        x = model.new_int_var(bx0, bx1, name+'.x')
        z = model.new_int_var(bz0, bz1, name+'.z')
        on = [model.new_bool_var(f'{name}.r{t}') for t in turns]
        model.add_exactly_one(on)
        clear = p.get('clear') or {}
        front, back = round(clear.get('front', 0)*U), round(clear.get('back', 0)*U)
        hw = sum(o*(w if t % 180 == 0 else d) for o, t in zip(on, turns))
        hd = sum(o*(d if t % 180 == 0 else w) for o, t in zip(on, turns))
        def grow(axis, sign):
            # Extra reach on one side: front or back clearance, depending on which way the piece faces.
            return sum(o*(front if FRONT[t][axis]*sign > 0 else back if FRONT[t][axis]*sign < 0 else 0) for o, t in zip(on, turns))
        body = [x-hw, z-hd, x+hw, z+hd]
        reach = [body[0]-grow(0, -1), body[1]-grow(1, -1), body[2]+grow(0, 1), body[3]+grow(1, 1)]
        layer = p.get('layer', 'floor')
        y = p.get('y') or LEVELS.get(layer, LEVELS['floor'])
        # On the ground and in the way of feet: kept out of door clearances and passages.
        ground = layer not in ('rug', 'curtain') and y[0] < 180
        P[name] = dict(spec=p, x=x, z=z, on=on, turns=turns, hw=hw, hd=hd, body=body, reach=reach, layer=layer, y=y,
                       ground=ground, flat=layer == 'rug', half=(w, d))
        model.add(body[0] >= bx0); model.add(body[1] >= bz0); model.add(body[2] <= bx1); model.add(body[3] <= bz1)
        if pinned:
            model.add(x == round(pinned['x']*U)); model.add(z == round(pinned['z']*U))
        if len(turns) > 1:
            costs.append(sum(o for o in on[1:]))   # only breaks ties between otherwise equal turns

    def apart(a, b, lit=None):
        sides = [model.new_bool_var('side') for _ in range(4)]
        for rule, side in zip((a[2] <= b[0], a[0] >= b[2], a[3] <= b[1], a[1] >= b[3]), sides):
            model.add(rule).only_enforce_if(side)
        if lit is None:
            model.add_bool_or(sides)
        else:
            model.add_bool_or(sides+[lit.negated()])

    def units(box):
        return [math.floor(box[0]*U), math.floor(box[1]*U), math.ceil(box[2]*U), math.ceil(box[3]*U)]

    exempt = set()
    for p in pieces:
        for g in _listed(p.get('gap')):
            exempt.add(frozenset((p['piece'], g['to'])))
            if g.get('minCm', 0) < 0:
                exempt.add((p['piece'], g['to'], 'overlap'))
    def level(a, b):
        return a[0] < b[1]-.5 and b[0] < a[1]-.5

    for name, a in P.items():
        floor = a['ground']
        for hole in area['holes']:
            apart(a['body'], units(hole))
        for s in area['solids']:
            apart(a['reach'] if floor else a['body'], units(s['box']))
        if a['flat']:
            continue
        for f in area['fixed']:
            if (name, f['id'], 'overlap') in exempt or not level(a['y'], f.get('y', LEVELS['floor'])):
                continue
            apart(a['body'] if frozenset((name, f['id'])) in exempt else a['reach'], units(f['box']))
        for box, y in taken:
            if level(a['y'], y):
                apart(a['reach'] if floor else a['body'], units(box))
        if not floor:
            continue
        for lane in lanes:
            apart(a['body'], units(lane))
    for o in area['openings']:
        floor = [a for a in P.values() if a['ground']]
        if not o['sliding'] or o['range'][1]-o['range'][0] < 2*SLIDING_OPEN:
            for a in floor:
                apart(a['body'], units(o['clear']))
            continue
        # Furniture may cover part of a wide sliding door, as long as one end of it stays usable.
        low = model.new_bool_var(o['id']+'.low')
        lo, hi = round(o['range'][0]*U), round(o['range'][1]*U)
        axis = 0 if o['side'] in 'NS' else 1
        for a in floor:
            hit = model.new_bool_var('hit')
            apart(a['body'], units(o['clear']), hit.negated())
            model.add(a['body'][axis] >= lo+SLIDING_OPEN*U).only_enforce_if([hit, low])
            model.add(a['body'][axis+2] <= hi-SLIDING_OPEN*U).only_enforce_if([hit, low.negated()])
    floor = [n for n, a in P.items() if not a['flat']]
    for i, m in enumerate(floor):
        for n in floor[i+1:]:
            if (m, n, 'overlap') in exempt or (n, m, 'overlap') in exempt:
                continue
            a, b = P[m], P[n]
            if not level(a['y'], b['y']):
                continue
            if frozenset((m, n)) in exempt or not (a['ground'] and b['ground']):
                apart(a['body'], b['body'])
            else:
                apart(a['reach'], b['body'])
                apart(a['body'], b['reach'])

    span = max(bx1-bx0, bz1-bz0)+1

    def centre(ref):
        if ref in P:
            return P[ref]['x'], P[ref]['z'], P[ref]['hw'], P[ref]['hd']
        if ref in anchors:
            l, t, r, u = (round(v*U) for v in anchors[ref])
            return (l+r)//2, (t+u)//2, (r-l)//2, (u-t)//2
        return None

    for name, a in P.items():
        p, x, z = a['spec'], a['x'], a['z']
        wall = walls.get(p.get('against')) or spans.get(p.get('against'))
        if wall and not p.get('fixed'):
            lit = relation(f'{name}.against')
            at, lo, hi = round(wall['at']*U), math.ceil(wall['range'][0]*U), math.floor(wall['range'][1]*U)
            off = round(p.get('offsetCm', 0)*U)
            flat, along = (1, 0) if wall['side'] in 'NS' else (0, 1)
            edge = a['body'][flat] if wall['side'] in 'NW' else a['body'][flat+2]
            model.add(edge == at+(off if wall['side'] in 'NW' else -off)).only_enforce_if(lit)
            if p['against'] in spans:
                # Across a window or a door, centred on it, whatever its own width.
                model.add((x if along == 0 else z) == (lo+hi)//2).only_enforce_if(lit)
            else:
                model.add(a['body'][along] >= lo).only_enforce_if(lit)
                model.add(a['body'][along+2] <= hi).only_enforce_if(lit)
            if p.get('centre'):
                soft(f'{name}.centre', (x if along == 0 else z)-(lo+hi)//2, 1, span)
        if p.get('facing'):
            target = centre(p['facing'])
            if not target:
                return dict(status='invalid', reason=f"{name} facing unknown {p['facing']}")
            lit = relation(f'{name}.facing')
            side = model.new_int_var(-span, span, name+'.lateral')
            for o, t in zip(a['on'], a['turns']):
                fx, fz = FRONT[t]
                ahead = (target[0]-x)*fx+(target[1]-z)*fz
                model.add(ahead >= 10*U).only_enforce_if([o, lit])
                model.add(side == (target[0]-x)*fz-(target[1]-z)*fx).only_enforce_if(o)
                if not wall:
                    # Looking at it, not past it: a free-standing piece has its target within about 60 degrees of straight ahead.
                    model.add(side <= 2*ahead).only_enforce_if([o, lit])
                    model.add(-side <= 2*ahead).only_enforce_if([o, lit])
            soft(f'{name}.facing', side, 3, span)
        for g in _listed(p.get('gap')):
            target = centre(g['to'])
            if not target:
                return dict(status='invalid', reason=f"{name} gap unknown {g['to']}")
            dx = model.new_int_var(0, span, 'dx'); model.add_abs_equality(dx, x-target[0])
            dz = model.new_int_var(0, span, 'dz'); model.add_abs_equality(dz, z-target[1])
            apartness = model.new_int_var(-span, span, f"{name}.gap.{g['to']}")
            model.add_max_equality(apartness, [dx-a['hw']-target[2], dz-a['hd']-target[3]])
            lit = relation(f"{name}.gap.{g['to']}")
            model.add(apartness >= round(g.get('minCm', 0)*U)).only_enforce_if(lit)
            if 'maxCm' in g:
                model.add(apartness <= round(g['maxCm']*U)).only_enforce_if(lit)
            if 'preferredCm' in g:
                soft(f"{name}.gap.{g['to']}", apartness-round(g['preferredCm']*U), 2, 2*span)
        if p.get('before') in P:
            # On the front side of another piece, whichever way that one ends up turned: a low table before its sofa.
            t, lit = P[p['before']], relation(f"{name}.before")
            for o, turn in zip(t['on'], t['turns']):
                fx, fz = FRONT[turn]
                # Past its front edge and within its width.
                model.add((x-t['x'])*fx+(z-t['z'])*fz >= t['half'][1]+5*U).only_enforce_if([o, lit])
                model.add((x-t['x'])*fz-(z-t['z'])*fx <= t['half'][0]).only_enforce_if([o, lit])
                model.add((x-t['x'])*fz-(z-t['z'])*fx >= -t['half'][0]).only_enforce_if([o, lit])
        for al in _listed(p.get('align')):
            target = centre(al['to'])
            if not target or al.get('axis') not in ('x', 'z', None):
                return dict(status='invalid', reason=name+' align')
            axis = al.get('axis') or (wall and ('x' if wall['side'] in 'NS' else 'z'))
            if not axis:
                # Lined up either way: whichever centre line is closer.
                ax = model.new_int_var(0, span, 'ax'); model.add_abs_equality(ax, x-target[0])
                az = model.new_int_var(0, span, 'az'); model.add_abs_equality(az, z-target[1])
                least = model.new_int_var(0, span, f"{name}.align.{al['to']}")
                model.add_min_equality(least, [ax, az])
                costs.append(2*least)
                labels.append((f"{name}.align.{al['to']}", least))
                continue
            diff = (x-target[0]) if axis == 'x' else (z-target[1])
            if al.get('exact'):
                model.add(diff == 0).only_enforce_if(relation(f"{name}.align.{al['to']}"))
            else:
                soft(f"{name}.align.{al['to']}", diff, 2, span)
        if p.get('on'):
            target = centre(p['on']['to'])
            if not target:
                return dict(status='invalid', reason=name+' on')
            lit = relation(f'{name}.on')
            if p['on'].get('loose'):
                # A rug lies under its piece and is centred on it as far as the room allows.
                body = a['body']
                model.add(body[0] <= target[0]).only_enforce_if(lit); model.add(body[2] >= target[0]).only_enforce_if(lit)
                model.add(body[1] <= target[1]).only_enforce_if(lit); model.add(body[3] >= target[1]).only_enforce_if(lit)
                soft(f'{name}.centred.x', x-target[0], 1, span)
                soft(f'{name}.centred.z', z-target[1], 1, span)
                continue
            model.add(x == target[0]+round(p['on'].get('dx', 0)*U)).only_enforce_if(lit)
            model.add(z == target[1]+round(p['on'].get('dz', 0)*U)).only_enforce_if(lit)

    model.add_assumptions(lits)
    model.minimize(sum(costs))
    solver = cp_model.CpSolver()
    solver.parameters.max_time_in_seconds = seconds
    solver.parameters.num_search_workers = 8
    status = solver.solve(model)
    if status == cp_model.INFEASIBLE:
        core = [model.proto.variables[i].name for i in solver.sufficient_assumptions_for_infeasibility()]
        return dict(status='blocked', conflicts=sorted(core))
    if status not in (cp_model.OPTIMAL, cp_model.FEASIBLE):
        return dict(status='timeout')
    placed = []
    for name, a in P.items():
        turn = next(t for o, t in zip(a['on'], a['turns']) if solver.value(o))
        box = [solver.value(e)/U for e in a['body']]
        placed.append(dict(piece=name, x=solver.value(a['x'])/U, z=solver.value(a['z'])/U, rotation=turn, box=box,
                           layer=a['layer'], y=a['y'], ground=a['ground']))
    off = [dict(relation=name, offCm=solver.value(cost)/U) for name, cost in labels if solver.value(cost) > 5*U]
    return dict(status='ok', optimal=status == cp_model.OPTIMAL, placements=placed, deviations=off)


def _grid(area, bodies):
    x0, z0 = area['bounds'][0]-60, area['bounds'][1]-60
    nx = math.ceil((area['bounds'][2]+60-x0)/CELL)
    nz = math.ceil((area['bounds'][3]+60-z0)/CELL)
    blocked = np.ones((nz, nx), bool)

    def cells(box, inner):
        if inner:   # cells whose centre lies inside
            a, b = math.ceil((box[0]-x0)/CELL-.5), math.floor((box[2]-x0)/CELL-.5)+1
            c, d = math.ceil((box[1]-z0)/CELL-.5), math.floor((box[3]-z0)/CELL-.5)+1
        else:       # every cell the box touches
            a, b = math.floor((box[0]-x0)/CELL+1e-6), math.ceil((box[2]-x0)/CELL-1e-6)
            c, d = math.floor((box[1]-z0)/CELL+1e-6), math.ceil((box[3]-z0)/CELL-1e-6)
        return slice(max(c, 0), max(d, 0)), slice(max(a, 0), max(b, 0))

    def beyond(edge, depth):
        lo, hi = edge['range']
        far = edge['at']+(depth if edge['side'] in 'SE' else -depth)
        a, b = sorted((edge['at'], far))
        return [lo, a, hi, b] if edge['side'] in 'NS' else [a, lo, b, hi]

    for r in area['floors']:
        blocked[cells(r, True)] = False
    for edge in area['open']:
        blocked[cells(beyond(edge, 50), True)] = False
    for o in area['openings']:
        blocked[cells(beyond(o, 30), True)] = False
    structure = blocked.copy()
    for s in area['solids']:
        # A door or an open edge sits in line with the walls around it. Do not let those walls close it.
        structure[cells(s['box'], False)] = True
    for o in area['openings']:
        structure[cells(beyond(o, 30), True)] = False
    for edge in area['open']:
        structure[cells(beyond(edge, 50), True)] = False
    for hole in area['holes']:
        structure[cells(hole, False)] = True
    occupied = structure.copy()
    for box in bodies:
        occupied[cells(box, False)] = True
    return dict(x0=x0, z0=z0, structure=structure, occupied=occupied, cells=cells, beyond=beyond)


def _walkable(blocked):
    free = ~blocked
    out = free.copy()
    for dz in range(-REACH, REACH+1):
        for dx in range(-REACH, REACH+1):
            if dz or dx:
                shifted = np.zeros_like(free)
                zs = slice(max(dz, 0), free.shape[0]+min(dz, 0)); zt = slice(max(-dz, 0), free.shape[0]+min(-dz, 0))
                xs = slice(max(dx, 0), free.shape[1]+min(dx, 0)); xt = slice(max(-dx, 0), free.shape[1]+min(-dx, 0))
                shifted[zt, xt] = free[zs, xs]
                out &= shifted
    return out


def _labels(walk):
    labels = np.zeros(walk.shape, int)
    count = 0
    for start in zip(*np.nonzero(walk)):
        if labels[start]:
            continue
        count += 1
        labels[start] = count
        stack = [start]
        while stack:
            z, x = stack.pop()
            for dz, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (z+dz, x+dx)
                if 0 <= n[0] < walk.shape[0] and 0 <= n[1] < walk.shape[1] and walk[n] and not labels[n]:
                    labels[n] = count
                    stack.append(n)
    return labels


def _doorways(area, grid):
    """For each way in or out, the grid cells from which it counts as reached."""
    ways = []
    for o in area['openings']:
        ways.append((o['id'], grid['cells'](o['clear'], True)))
    for g in area['open']:
        ways.append((g['id'], grid['cells'](grid['beyond'](g, -40), True)))
    return ways


def passage(area, placements):
    """Whether every door and open side of the zone can still be reached from every other."""
    bodies = [p['box'] for p in placements if p.get('ground', p.get('layer', 'floor') == 'floor')]
    grid = _grid(area, bodies+[f['box'] for f in area['fixed'] if f.get('y', [0])[0] < 180])
    labels = _labels(_walkable(grid['occupied']))
    ways = _doorways(area, grid)
    seen = {name: set(np.unique(labels[where]))-{0} for name, where in ways}
    common = set.intersection(*seen.values()) if seen else {1}
    if common or len(ways) < 2:
        return dict(unreachable=[name for name, s in seen.items() if not s], grid=grid, ways=ways)
    counts = {}
    for s in seen.values():
        for c in s:
            counts[c] = counts.get(c, 0)+1
    main = max(counts, key=counts.get) if counts else 0
    return dict(unreachable=[name for name, s in seen.items() if main not in s], main=main, labels=labels, grid=grid, ways=ways)


def _lane(area, check, placements):
    """A passage to reserve: the cheapest route between two ways in that the furniture has cut apart."""
    grid = check['grid']
    import cv2
    walk = _walkable(grid['structure'])
    # Prefer a route along the walls: a passage through the middle leaves less room for large pieces.
    edge = np.minimum(cv2.distanceTransform(walk.astype(np.uint8), cv2.DIST_L1, 3), 40)
    cost = np.where(_walkable(grid['occupied']), 1, 30)+edge*.2
    ways = dict(check['ways'])
    targets = [n for n in ways if n not in check['unreachable']]
    lanes = []
    for name in check['unreachable']:
        sources = [c for c in zip(*np.nonzero(_mask(walk, ways[name])))]
        goal = np.zeros(walk.shape, bool)
        for t in targets or [n for n in ways if n != name][:1]:
            goal |= _mask(walk, ways[t])
        if not sources or not goal.any():
            return None
        best = {s: 0 for s in sources}
        heap = [(0, s, None) for s in sources]
        came, end = {}, None
        while heap:
            d, at, prev = heapq.heappop(heap)
            if at in came:
                continue
            came[at] = prev
            if goal[at]:
                end = at
                break
            for dz, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (at[0]+dz, at[1]+dx)
                if 0 <= n[0] < walk.shape[0] and 0 <= n[1] < walk.shape[1] and walk[n] and n not in came:
                    nd = d+cost[n]
                    if nd < best.get(n, 1e18):
                        best[n] = nd
                        heapq.heappush(heap, (nd, n, at))
        if end is None:
            return None
        path = []
        while end is not None:
            path.append(end)
            end = came[end]
        half = LANE-(REACH+.5)*CELL   # a route that hugs a wall must still leave the full width beside it
        run, line = [path[0], path[0]], None
        def box(a, b):
            xs = sorted((grid['x0']+(a[1]+.5)*CELL, grid['x0']+(b[1]+.5)*CELL))
            zs = sorted((grid['z0']+(a[0]+.5)*CELL, grid['z0']+(b[0]+.5)*CELL))
            return [float(xs[0]-half), float(zs[0]-half), float(xs[1]+half), float(zs[1]+half)]
        for cell in path[1:]:
            step = 0 if cell[0] == run[1][0] else 1
            if line in (None, step):
                run[1], line = cell, step
            else:
                lanes.append(box(*run))
                run, line = [run[1], cell], step
        lanes.append(box(*run))
    return lanes


def _mask(walk, where):
    mask = np.zeros(walk.shape, bool)
    mask[where] = walk[where]
    return mask


def place(area, pieces, seconds=5):
    """Solve the relations, then make sure the zone can still be walked through.

    status: ok, blocked (proved impossible, with the relations in conflict), timeout or invalid.
    """
    pieces = [dict(p) for p in pieces]
    dropped, lanes = [], []
    for _ in range(8):
        result = _groups(area, pieces, lanes, seconds)
        if result['status'] == 'blocked':
            names = {c.split('.')[0] for c in result.get('conflicts', [])}
            spare = [p for p in pieces if p.get('optional') and (p['piece'] in names or not names)]
            if spare:
                # Leave out what was marked as dispensable before giving up: one piece at a time, the least important
                # first and, among equals, one that takes floor before a lamp or a curtain that does not.
                worst = max(p.get('rank', 3) for p in spare)
                spare = [p for p in spare if p.get('rank', 3) == worst]
                spare = ([p for p in spare if p.get('layer', 'floor') == 'floor'] or spare)[-1:]
                dropped += [p['piece'] for p in spare]
                gone = set(dropped)
                pieces = [_without(p, gone) for p in pieces if p['piece'] not in gone]
                continue
            if lanes:
                result['conflicts'] = result.get('conflicts', [])+['passage']
        if result['status'] != 'ok':
            break
        check = passage(area, result['placements'])
        if not check['unreachable']:
            break
        more = _lane(area, check, result['placements'])
        if not more:
            result = dict(status='blocked', conflicts=['passage:'+n for n in check['unreachable']])
            break
        lanes += more
    else:
        result = dict(status='blocked', conflicts=['passage'])
    result['dropped'] = dropped
    result['lanes'] = [[round(v, 1) for v in lane] for lane in lanes]
    return result


def _groups(area, pieces, lanes, seconds):
    """Solve pieces that refer to each other together, largest group first, each around the ones before it.

    Much faster than one joint search. If a later group no longer fits, fall back to the joint search.
    """
    names = {p['piece'] for p in pieces}
    parent = {n: n for n in names}

    def find(n):
        while parent[n] != n:
            parent[n] = parent[parent[n]]
            n = parent[n]
        return n

    for p in pieces:
        refs = [p.get('facing'), p.get('before'), (p.get('on') or {}).get('to')]
        refs += [r['to'] for key in ('gap', 'align') for r in _listed(p.get(key))]
        for r in refs:
            if r in names:
                parent[find(p['piece'])] = find(r)
    groups = {}
    for p in pieces:
        groups.setdefault(find(p['piece']), []).append(p)
    if len(groups) < 2:
        return _solve(area, pieces, lanes, seconds)
    # A curtain has one place, its window: it goes first and the furniture is arranged clear of it.
    order = sorted(groups.values(), key=lambda g: (any(p.get('layer') != 'curtain' for p in g),
                                                   -sum(p['size'][0]*p['size'][1] for p in g if p.get('layer', 'floor') == 'floor')))
    merged = dict(status='ok', optimal=True, placements=[], deviations=[])
    for group in order:
        taken = [(p['box'], p['y']) for p in merged['placements'] if p['layer'] != 'rug']
        part = _solve(area, group, lanes, seconds, taken)
        if part['status'] != 'ok':
            # The first group had the zone to itself: what it cannot do, the whole cannot do either.
            if part['status'] == 'invalid' or (part['status'] == 'blocked' and group is order[0]):
                return part
            return _solve(area, pieces, lanes, seconds*3)
        merged['placements'] += part['placements']
        merged['deviations'] += part['deviations']
        merged['optimal'] &= part['optimal']
    wanted = [p['piece'] for p in pieces]
    merged['placements'].sort(key=lambda p: wanted.index(p['piece']))
    return merged


def _without(piece, gone):
    """The same piece, minus the relations that pointed at something no longer being placed."""
    piece = dict(piece)
    for key in ('facing', 'before'):
        if piece.get(key) in gone:
            del piece[key]
    if (piece.get('on') or {}).get('to') in gone:
        del piece['on']
    for key in ('gap', 'align'):
        if key in piece:
            piece[key] = [r for r in _listed(piece[key]) if r['to'] not in gone]
    return piece


def changes(result):
    """Coordinates in the fields the existing action list already uses."""
    return {p['piece']: [dict(field='X', value=str(round(p['x'], 1))), dict(field='Z', value=str(round(p['z'], 1))),
                         dict(field='Rotation', value=str(p['rotation']))] for p in result.get('placements', [])}
