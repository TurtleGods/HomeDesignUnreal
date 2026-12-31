"""One zone at a time: what the model is told about it, and how the relations it answers become actions.

Reads the scene and the catalogue. Never returns a project, a path or a command.
"""
import time
import math

import placement
from design_agent import AREAS, ZH, box, requested, zones as labelled
from visual_library import PIECES, ROOMS, ZONE_PIECES, asked, function, kind as category

SIDE = dict(N='north', S='south', W='west', E='east')
LIBRARY = dict(living='living room', dining='dining room', entry='entryway', kitchen='kitchen', bedroom='bedroom', study='study',
               bathroom='bathroom', balcony='balcony')
WALL = .15


def scene_items(scene):
    """The items of the scene, followed by a floor and walls standing in for a plain shell room."""
    items = list(scene['Items'])
    room = scene.get('Room') or {}
    if not room or not room.get('UseDefaultShell', True):
        return items
    w, d, cx, cz = room['Width'], room['Depth'], room.get('CenterX', 0), room.get('CenterZ', 0)
    x0, z0, x1, z1 = cx-w/2, cz-d/2, cx+w/2, cz+d/2

    def part(kind, name, l, t, r, u):
        return dict(Kind=kind, Name=name, X=(l+r)/2, Z=(t+u)/2, Y=0, Width=r-l, Depth=u-t, Height=room.get('Height', 2.8),
                    Rotation=0, Shell=True)

    items.append(part('floorzone', '房間', x0, z0, x1, z1))
    for side, lo, hi in (('Back', x0, x1), ('Left', z0, z1)):
        at, mid = lo, (lo+hi)/2
        cuts = sorted((o for o in room.get('Openings', []) if o.get('Wall', 'Back') == side), key=lambda o: o['Center'])

        def piece(kind, name, a, b):
            return part(kind, name, a, z0-WALL, b, z0) if side == 'Back' else part(kind, name, x0-WALL, a, x0, b)

        for o in cuts:
            a, b = max(lo, mid+o['Center']-o['Width']/2), min(hi, mid+o['Center']+o['Width']/2)
            if a > at+.01:
                items.append(piece('wall', '牆', at, a))
            items.append(piece('windowwall' if o.get('IsWindow') else 'doorway', '窗' if o.get('IsWindow') else '門', a, b))
            at = b
        if hi > at+.01:
            items.append(piece('wall', '牆', at, hi))
    # The shell draws no wall on these two sides, but the room still ends there.
    items.append(part('wall', '房間前緣', x0, z1, x1, z1+WALL))
    items.append(part('wall', '房間右緣', x1, z0, x1+WALL, z1))
    return items


def zone_list(scene, prompt):
    """The requested rooms, grouped by the floor they stand on. Rooms sharing a floor are designed together."""
    items = scene_items(scene)
    rooms, _ = requested(prompt)
    found = labelled(items, rooms)
    shell = [f'I{n}' for n, i in enumerate(items, 1) if i.get('Shell') and i['Kind'] == 'floorzone']
    marked = any(i['Kind'] == 'floorzone' and not i.get('Shell') and not i.get('IsOutdoor') for i in items)
    guessed = {}
    if marked and any(not found[r] for r in rooms):
        guessed = infer(items)
    groups = []
    for room in rooms:
        floors = [f['floor'] for f in found[room]] or [f for f, r in guessed.items() if r == room] or ([] if marked else shell)
        parts = _rooms(items, floors)
        if len(parts) > 1:
            # Three bedrooms are three zones. Naming one in the request picks it.
            named = [p for p in parts if any(_title(items, f) and _title(items, f) in prompt for f in p)]
            parts = (named or parts)[:4]
        for part in parts:
            for g in groups:
                if set(g['floors']) & set(part):
                    if room not in g['rooms']:
                        g['rooms'].append(room)
                    g['floors'] = sorted(set(g['floors']) | set(part), key=lambda f: int(f[1:]))
                    break
            else:
                groups.append(dict(rooms=[room], floors=part, inferred=not found[room] and bool(guessed),
                                   title=_title(items, max(part, key=lambda f: _size(items, f))) if len(parts) > 1 else ''))
    seen = {}
    for g in groups:
        key = '+'.join(g['rooms'])
        seen[key] = seen.get(key, 0)+1
        g.update(key=key if seen[key] == 1 else f'{key}{seen[key]}', label=g.pop('title') or '、'.join(ZH[r] for r in g['rooms']))
    return items, groups


def _size(items, floor):
    i = items[int(floor[1:])-1]
    return i['Width']*i['Depth']


def _title(items, floor):
    """The name a floor goes by: 「B03F07 主臥室地板」 is 主臥室."""
    import re
    i = items[int(floor[1:])-1]
    name = re.sub(r'^[A-Za-z0-9\-_]+\s*', '', (i.get('PlanLabel') or i.get('Name') or '').strip())
    return re.sub(r'(地板|地面|floor)$', '', name).strip()


def _rooms(items, floors):
    """Floors that touch each other are one room."""
    rest, parts = list(floors), []
    while rest:
        part, grew = [rest.pop(0)], True
        while grew:
            grew = False
            for f in list(rest):
                b = box(items[int(f[1:])-1])
                for g in part:
                    c = box(items[int(g[1:])-1])
                    # A shared edge, or an overlap, of at least 30 cm, with no wall standing along most of it.
                    dx, dz = min(b[2], c[2])-max(b[0], c[0]), min(b[3], c[3])-max(b[1], c[1])
                    if dx >= -3 and dz >= -3 and max(dx, dz) >= 30 and not _walled(items, b, c):
                        part.append(f); rest.remove(f); grew = True
                        break
        parts.append(sorted(part, key=lambda f: int(f[1:])))
    # A threshold or a vestibule is no room of its own: it goes with the room it touches.
    big = [p for p in parts if sum(_size(items, f) for f in p) >= 1.5] or parts[:1]
    for small in [p for p in parts if p not in big]:
        for f in small:
            b = box(items[int(f[1:])-1])
            for part in big:
                if any(min(b[2], c[2])-max(b[0], c[0]) >= -3 and min(b[3], c[3])-max(b[1], c[1]) >= -3
                       for c in (box(items[int(g[1:])-1]) for g in part)):
                    part.append(f)
                    break
    return [sorted(p, key=lambda f: int(f[1:])) for p in big]


def _walled(items, b, c):
    """Whether walls or doors stand along most of the edge two floors share."""
    l, u, r, d = max(b[0], c[0]), max(b[1], c[1]), min(b[2], c[2]), min(b[3], c[3])
    along = 0 if r-l >= d-u else 1                      # the shared edge runs along x or along z
    strip = [l, u-14, r, d+14] if along == 0 else [l-14, u, r+14, d]
    length = (r-l) if along == 0 else (d-u)
    covered = 0
    for i in items:
        if i['Kind'] in ('wall', 'doorway', 'windowwall', 'slidingdoor') and not i.get('Shell'):
            w = box(i)
            if min(w[2], strip[2]) > max(w[0], strip[0]) and min(w[3], strip[3]) > max(w[1], strip[1]):
                covered += max(0, min(w[along+2], strip[along+2])-max(w[along], strip[along]))
    return covered >= .6*length


def infer(items):
    """A guess at what each unlabelled floor is, from what stands on it and its size. Labelled floors are left alone."""
    known = [a for aliases, _ in AREAS.values() for a in aliases]
    floors = [(f'I{n}', i) for n, i in enumerate(items, 1) if i['Kind'] == 'floorzone' and not i.get('Shell')
              and not any(a in ((i.get('PlanLabel') or '')+' '+(i.get('Name') or '')).lower() for a in known)]
    guess = {}
    inside = lambda i, b: b[0] <= i.get('X', 0)*100 <= b[2] and b[1] <= i.get('Z', 0)*100 <= b[3]
    for f, i in floors:
        b, area = box(i), i['Width']*i['Depth']
        names = ' '.join((o.get('Name') or '')+(o.get('ModelId') or '') for o in items if o['Kind'] not in STRUCTURE and inside(o, b))
        if i.get('IsOutdoor'):
            guess[f] = 'balcony'
        elif any(t in names for t in ('馬桶', '浴缸', '淋浴', '洗手台', 'toilet')):
            guess[f] = 'bathroom'
        elif any(t in names for t in ('檯面', '流理台', '瓦斯爐', '冰箱', '廚')):
            guess[f] = 'kitchen'
        elif area < 1.2:
            continue                # a threshold or a recess
        elif area < 4.5:
            guess[f] = 'bathroom'
        else:
            guess[f] = 'bedroom'
    # The largest room that is not wet, outdoors or a kitchen is where people sit together.
    dry = [f for f, i in floors if guess.get(f) == 'bedroom']
    if dry:
        guess[max(dry, key=lambda f: _size(items, f))] = 'living'
    return guess


STRUCTURE = ('floorzone', 'wall', 'doorway', 'windowwall', 'slidingdoor', 'column', 'beam', 'ceilingpanel')


def _beyond(items, edge, skip):
    """The label of the floor on the other side of a door or an open edge."""
    lo, hi = edge['range']
    out = 45 if edge['side'] in 'SE' else -45
    x, z = ((lo+hi)/2, edge['at']+out) if edge['side'] in 'NS' else (edge['at']+out, (lo+hi)/2)
    for n, i in enumerate(items, 1):
        if i['Kind'] == 'floorzone' and f'I{n}' not in skip:
            b = box(i)
            if b[0] <= x <= b[2] and b[1] <= z <= b[3]:
                return (i.get('PlanLabel') or i.get('Name') or '').strip()
    return ''


def _run(edge):
    axis = 'x' if edge['side'] in 'NS' else 'z'
    return f"{axis} {edge['range'][0]:.0f}..{edge['range'][1]:.0f}"


def describe(items, zone, height):
    """Plain text for the model: every wall, opening and fixed thing of the zone, with the ids it must use."""
    area = placement.space(items, zone['floors'])
    b = area['bounds']
    lines = [f"ZONE {zone['key']} ({zone['label']}). x {b[0]:.0f}..{b[2]:.0f}, z {b[1]:.0f}..{b[3]:.0f} cm, ceiling {height:.0f} cm. "
             f"North is smaller z (top of the plan), west is smaller x."]
    if zone.get('inferred'):
        lines.append('The plan does not label this room. What it is was guessed from its size and what stands in it.')
    if area['holes']:
        lines.append('Not part of the zone: '+'; '.join(f"x {h[0]:.0f}..{h[2]:.0f} z {h[1]:.0f}..{h[3]:.0f}" for h in area['holes']))
    lines.append('WALLS id, side, where, free length')
    for w in area['walls']:
        glass = [g for g in area['windows'] if g['side'] == w['side'] and g['at'] == w['edge'] and g['range'][0] >= w['range'][0]-.1 and g['range'][1] <= w['range'][1]+.1]
        note = ''.join(f", window {g['id']} at {_run(g)}" for g in glass)
        shell = all(items[int(s['id'][1:])-1].get('Name', '').startswith('房間') for s in area['solids']
                    if _touches(s['box'], w)) and any(_touches(s['box'], w) for s in area['solids'])
        note += _taken(w, area['fixed'])
        if w.get('column'):
            # Seen from the room: what stands against the south face of a column has the column to its north.
            face = SIDE[dict(N='S', S='N', E='W', W='E')[w['side']]]
            lines.append(f"{w['id']} {face} face of column {w['column']}, {_run(w)} at {'z' if w['side'] in 'NS' else 'x'} {w['at']:.0f}, "
                         f"{w['length']:.0f} cm{_taken(w, area['fixed'])}")
            continue
        lines.append(f"{w['id']} {SIDE[w['side']]} wall, {_run(w)}, {w['length']:.0f} cm{note}{' (edge of the room, no wall is drawn there)' if shell else ''}")
    if area['openings']:
        lines.append('DOORS id, side, where, leads to. Their clearance is kept free for you.')
        for o in area['openings']:
            to = _beyond(items, o, zone['floors'])
            lines.append(f"{o['id']} {SIDE[o['side']]} {'sliding door' if o['sliding'] else 'door'}, {_run(o)}{', to '+to if to else ''}")
    if area['open']:
        lines.append('OPEN SIDES id, side, where, continues into')
        for o in area['open']:
            lines.append(f"{o['id']} {SIDE[o['side']]}, {_run(o)}, {_beyond(items, o, zone['floors']) or 'the next space'}")
    light = [f"{SIDE[g['side']]} ({g['id']})" for g in area['windows']]+[f"{SIDE[o['side']]} ({o['id']}, glass door)" for o in area['openings'] if o['sliding']]
    lines.append('DAYLIGHT from '+', '.join(light)+'. Seats and desks gain from it; a screen facing it glares.' if light else
                 'DAYLIGHT none: this zone has no window of its own. Rely on lamps.')
    if area['fixed']:
        lines.append('ALREADY THERE, not moved: id, name, footprint')
        for f in area['fixed'][:24]:
            i, r = items[int(f['id'][1:])-1], f['box']
            lines.append(f"{f['id']} {i.get('Name', '')}, x {r[0]:.0f}..{r[2]:.0f} z {r[1]:.0f}..{r[3]:.0f}, height {i['Height']*100:.0f}")
    return area, '\n'.join(lines)


def _taken(wall, fixed):
    """What already stands along a wall, and the longest stretch of it that is still free."""
    axis = 0 if wall['side'] in 'NS' else 1
    lo, hi = wall['range']
    runs = sorted((max(lo, f['box'][axis]), min(hi, f['box'][axis+2]), f['id']) for f in fixed if _touches(f['box'], wall))
    runs = [r for r in runs if r[1]-r[0] > 5]
    if not runs:
        return ''
    free, at = 0, lo
    for a, b, _ in runs:
        free, at = max(free, a-at), max(at, b)
    free = max(free, hi-at)
    letter = 'x' if axis == 0 else 'z'
    return ', ' + ', '.join(f"{i} stands at {letter} {a:.0f}..{b:.0f}" for a, b, i in runs) + f", longest free stretch {max(0, free):.0f} cm"


def _touches(rect, wall):
    lo, hi = wall['range']
    strip = [lo, wall['at']-25, hi, wall['at']+25] if wall['side'] in 'NS' else [wall['at']-25, lo, wall['at']+25, hi]
    return min(rect[2], strip[2])-max(rect[0], strip[0]) > 0 and min(rect[3], strip[3])-max(rect[1], strip[1]) > 0


def role(model):
    """How a catalogue model behaves in a room, from its type, name and properties. Defaults, not measurements."""
    props = model.get('props') or {}
    kind = category(model)
    w, d, h = model['size']
    if props.get('hanging') or (kind == 'lamp' and 'ceiling_offset_m' in props):
        return dict(kind=kind, layer='overhead')
    if kind == 'curtain':
        return dict(kind=kind, layer='curtain')
    if kind == 'rug':
        return dict(kind=kind, layer='rug')
    if props.get('rests_on_surfaces'):
        return dict(kind=kind, layer='support')
    if kind == 'tv' or props.get('default_elevation_m', 0) >= .6:
        return dict(kind=kind, layer='wall')
    clear = {}
    if function(model) in ('counter', 'fridge'):
        return dict(kind=kind, layer='floor', clear=dict(front=90))      # the kitchen aisle
    if kind in ('cabinet', 'shelf', 'tvstand', 'appliance') and d < w:
        clear = dict(front=45)          # room to open a door or a drawer
    if kind == 'chair':
        clear = dict(back=35)           # room to pull it out
    return dict(kind=kind, layer='floor', clear=clear)


def bottom(model, height):
    """Where the app puts the underside of a new model, in cm."""
    props = model.get('props') or {}
    if props.get('hanging') or 'ceiling_offset_m' in props:
        return height-model['size'][2]-props.get('ceiling_offset_m', 0)*100
    return .0 if category(model) == 'rug' else props.get('default_elevation_m', 0)*100


HOW = dict(floor='stands on the floor', overhead='hangs from the ceiling, give on', curtain='hangs across a window or sliding door, give against',
           rug='lies under furniture, give on', support='rests on another piece, give on', wall='mounted on a wall, give against')


def by_piece(job, zone, area, alone):
    """The candidates of this zone, one group per piece. A piece without a model that fits says why."""
    catalog = {m['ref']: m for m in job['catalog']}
    named = asked(job.get('prompt', ''))
    usual = [k for r in zone['rooms'] for k in ZONE_PIECES[LIBRARY[r]]]
    x0, z0, x1, z1 = area['bounds']
    hangs = bool(area['windows']) or any(o['sliding'] for o in area['openings'])
    lines = ['CANDIDATES by piece: id, name, width x depth x height cm, main colour. Take one model per piece you use. A piece with no model goes in missing.']
    refs = []
    for entry in job['pieces']:
        key = entry['piece']
        if key not in usual and not (entry['asked'] and alone):     # an unusual piece goes to the only zone there is
            continue
        rows, reason = [], entry.get('reason', '')
        for ref in entry['refs']:
            m = catalog.get(ref)
            if not m:
                continue
            r = role(m)
            w, d, _ = m['size']
            if r['layer'] in ('floor', 'rug') and not ((w <= x1-x0 and d <= z1-z0) or (w <= z1-z0 and d <= x1-x0)):
                reason = reason or 'every candidate is larger than this zone'
                continue
            rows.append((ref, m, r))
        if key == 'curtain' and not hangs:
            rows, reason = [], 'this zone has no window or sliding door to hang it on'
        head = f"{key.replace('_', ' ')} {entry['label']}" + (', asked for' if key in named else '')
        if not rows:
            lines.append(f"{head}: none. {reason or 'nothing fits'}")
            continue
        lines.append(f"{head}. {HOW[rows[0][2]['layer']]}")
        look = {row[0]: row for row in job.get('candidates', [])}
        for ref, m, r in rows:
            w, d, h = m['size']
            tags = look.get(ref)
            lines.append(f"  {ref} {m['name']}, {w:.0f} x {d:.0f} x {h:.0f}" + (f", colour {tags[5]}" if tags and len(tags) > 5 else ''))
            refs.append(ref)
    return '\n'.join(lines), refs


def candidates(job, zone, area=None, alone=True):
    """Catalogue rows offered for this zone: the visual shortlist first, in the categories its rooms use."""
    if job.get('pieces') and area:
        return by_piece(job, zone, area, alone)
    wanted = list(dict.fromkeys(k for r in zone['rooms'] for k in ROOMS[LIBRARY[r]][1]))+['object']
    catalog = {m['ref']: m for m in job['catalog']}
    picked = [row[0] for row in job.get('candidates', []) if row[0] in catalog]
    rows = []
    for ref in picked:
        m = catalog[ref]
        r = role(m)
        if r['kind'] in wanted:
            rows.append((wanted.index(r['kind']), ref, m, r))
    rows.sort(key=lambda t: t[0])
    lines = ['CANDIDATES id, category, name, width x depth x height cm, how it is placed']
    how = HOW
    for _, ref, m, r in rows:
        w, d, h = m['size']
        lines.append(f"{ref} {r['kind']}, {m['name']}, {w:.0f} x {d:.0f} x {h:.0f}, {how[r['layer']]}")
    return '\n'.join(lines), [ref for _, ref, _, _ in rows]


def context(job):
    """Everything the first request of each zone needs, as text. Empty when the scene has no zone to design."""
    items, groups = zone_list(job['scene'], job['prompt'])
    out = []
    for zone in groups:
        area, text = describe(items, zone, job['height'])
        listing, refs = candidates(job, zone, area, len(groups) == 1)
        rules = ' '.join(RULES.get(r, AREAS[r][1]) for r in zone['rooms'])
        # The old rule kept curtains off doors. Here the solver hangs one across a sliding door and keeps the way through.
        rules = rules.replace('，窗簾避開門', '，窗簾掛在窗或落地拉門上')
        out.append(dict(key=zone['key'], label=zone['label'], rooms=zone['rooms'], floors=zone['floors'],
                        text=text+'\n'+listing+'\nLOCAL RULES '+rules, models=refs))
    return out


# Zone rules that only make sense when the solver places the pieces.
RULES = dict(kitchen='下櫃與冰箱各靠一面牆（against），排成一列，前方 90 公分走道由本機保留。ALREADY THERE 裡的檯面就是既有下櫃：有它就不必再加下櫃，爐具與小家電可直接 on 它的 I 編號，抽油煙機掛在它所靠的牆。牆上已有東西時，只能用 longest free stretch 以內的寬度。爐具放在下櫃上（on 下櫃的 id），抽油煙機掛在同一面牆並 on 爐具，'
                     '吊櫃掛在下櫃所靠的牆。冰箱放在離入口近的一端。不要擋住通往陽台或後門的門。小家電 on 下櫃或中島。')


def _number(ref, offset):
    return f"N{offset+int(ref[1:])}" if ref[:1] == 'N' and ref[1:].isdigit() else ref


def _smaller(conflicts, meta, catalog, done=()):
    """A piece named in the conflicts and the closest smaller model that does the same job, or None."""
    names = [c.split('.')[0] for c in conflicts if c.split('.')[0] in meta] or list(meta)
    area = lambda m: m['size'][0]*m['size'][1]
    for name in sorted(dict.fromkeys(names), key=lambda n: -area(meta[n]['model'])):
        m = meta[name]['model']
        if meta[name]['role']['layer'] not in ('floor', 'rug') or name in done:
            continue
        # One size down, once: a sideboard is not swapped for a wardrobe, nor a room rug for a doormat.
        same = [o for o in catalog.values() if function(o) == function(m) and role(o)['layer'] == meta[name]['role']['layer']
                and .45*area(m) <= area(o) < .9*area(m) and o['size'][0] <= m['size'][0] and o['size'][1] <= m['size'][1]+10
                and .6*m['size'][2] <= o['size'][2] <= 1.5*m['size'][2]]
        if same:
            return name, max(same, key=area)
    return None


def _fits(area, spec):
    """The walls a piece can stand against when nothing else is in the zone."""
    alone = {k: v for k, v in spec.items() if k in ('piece', 'size', 'layer', 'y', 'clear')}
    return [w['id'] for w in area['walls'] if placement.place(area, [dict(alone, against=w['id'])])['status'] == 'ok']


def compile_zone(job):
    """Relations for one zone in, an action list and a report out. Other arrangements of the same pieces are solved as well
    and the one that holds best is kept, so that comparing them costs no further request."""
    global _UNTIL
    ask, started = job['compile'], time.time()
    # Someone is waiting for the render. Past this, no further rescue is tried and the zone is reported as it stands.
    _UNTIL = started+LIMIT
    first = _compile(job)
    first['pieces'] = ask['pieces']
    last = ask.get('previous') or {}
    if last and first['status'] == 'ok':
        # A revision may solve to what is already on screen, when the model it asked for did not fit either.
        spot = lambda at: {n: (round(p['x']), round(p['z']), p['rotation'], p['model']) for n, p in at.items()}
        rest = lambda pieces: [p for p in pieces if p.get('id') not in first['at']]
        first['same'] = spot(first['at']) == spot(last.get('at') or {}) and rest(ask['pieces']) == rest(last.get('pieces') or [])
    options = [o for o in ask.get('options') or [] if o.get('moves')][:2]
    if not options or ask.get('previous') or first['status'] == 'invalid':
        return first
    tried = [('as given', first)]
    for n, o in enumerate(options, 1):
        if time.time()-started > 150:
            break       # comparing is a bonus: the person is waiting for the first render
        moves = {m.get('id'): m for m in o['moves']}
        # What the first arrangement learnt about sizes holds for the others: start from the models that fitted.
        fitted = lambda p: dict(p, model=first['at'][p['id']]['model']) if p.get('id') in first['at'] else p
        pieces = [dict(fitted(p), against=moves[p['id']].get('against', ''), facing=moves[p['id']].get('facing', '')) if p.get('id') in moves
                  else fitted(p) for p in ask['pieces']]
        # One direct attempt each: an arrangement that needs rescuing is not the better one.
        out = _compile(dict(job, compile=dict(ask, pieces=pieces)), quick=True)
        out['pieces'] = pieces
        tried.append((str(o.get('name') or f'option {n}'), out))
    # A clear margin: the arrangement the designer put first wins unless another is plainly better.
    name, best = min(tried, key=lambda t: _cost(t[1])+(0 if t[1] is first else 20))
    line = 'ARRANGEMENTS solved locally: '+'; '.join(
        n+': '+('not solvable' if o['status'] != 'ok' else '%d placed, compromise %.0f' % (o['placed'], _cost(o))) for n, o in tried)
    line += f'. Kept: {name}. The pieces below are that arrangement: revise from it.'
    return dict(best, report=line+'\n'+best['report'], strategy=name, strategies=len(tried))


LIMIT = 90
_UNTIL = float('inf')


def _late():
    return time.time() > _UNTIL


def _cost(out):
    """How much an arrangement gives up: pieces left out weigh most, then swaps and moves. Distances are not counted:
    an arrangement that asks for less, a sofa turned to the window instead of the screen, would win for asking less."""
    if out['status'] != 'ok':
        return 1e6
    return 120*out['left']+50*out['dropped']+40*out['skipped']+30*out['swapped']+25*out['moved']


def _compile(job, swaps=(), left=(), moved=(), quick=False):
    """One arrangement: relations in, an action list and a report out. Nothing is written anywhere."""
    ask = job['compile']
    items = scene_items(job['scene'])
    catalog = {m['ref']: m for m in job['catalog']}
    height, offset = job['height'], ask.get('offset', 0)
    area = placement.space(items, ask['floors'])
    known = {w['id'] for w in area['walls']+area['openings']+area['windows']+area['open']} | {f['id'] for f in area['fixed']}
    notes, specs, meta, riders = [], [], {}, []
    # 「M82 橡木色收納床」 is M82: the model sometimes repeats the name it read.
    short = lambda p: dict(p, model=str(p.get('model') or '').split(' ')[0])
    # A revision moves only what it changes: a piece given exactly as before stays where the last trial put it.
    previous = ask.get('previous') or {}
    before, kept_from = previous.get('at') or {}, {q.get('id'): short(q) for q in previous.get('pieces') or []}
    wanted = [short(p) for p in ask['pieces'] if p.get('id')]
    names = {p['id'] for p in wanted}

    def ref(value, piece, what):
        if not value:
            return None
        if value in names and value != piece or value in known:
            return value
        notes.append(f"{piece}: {what} {value} is not an id of this zone, ignored")
        return None

    # What rests on a piece is not solved itself: something hung over it lines up with its support.
    by_id = {p['id']: p for p in wanted}
    carried = {p['id']: p.get('on') for p in wanted if catalog.get(p.get('model')) and role(catalog[p['model']])['layer'] == 'support'}
    for p in wanted:
        name, m = p['id'], catalog.get(p.get('model'))
        if not (name[:1] == 'N' and name[1:].isdigit()) or name in meta:
            notes.append(f"{name}: piece ids must be N1, N2… and unique, skipped")
            continue
        if not m:
            notes.append(f"{name}: {p.get('model')} is not a catalogue id, skipped")
            continue
        r = role(m)
        w, d, h = m['size']
        meta[name] = dict(model=m, role=r, ask=p)
        on = ref(p.get('on'), name, 'on')
        if r['layer'] != 'support' and on in carried:
            on = ref(carried[on], name, 'on')
        if r['layer'] == 'support':
            # Solved after its support has a place.
            riders.append((name, on))
            continue
        y0 = bottom(m, height)
        # 1 the zone is pointless without it, 2 expected, 3 good to have, 4 a finishing touch. From 3 on it may be left out.
        rank = meta[name]['rank'] = min(4, max(1, int(p.get('priority') or (3 if p.get('optional') else 2))))
        spec = dict(piece=name, size=[w, d], layer=r['layer'], y=[y0, y0+h], optional=rank >= 3, rank=rank)
        last = before.get(name)
        if last and kept_from.get(name) == p and last.get('model') == m['ref'] and r['layer'] in ('floor', 'wall'):
            spec['fixed'] = dict(x=last['x'], z=last['z'], rotation=last['rotation'])     # not changed, so not moved
        if r.get('clear'):
            spec['clear'] = r['clear']
        against = ref(p.get('against'), name, 'against')
        if against and against[:1] in 'WDG':
            if against[:1] != 'W' and r['layer'] != 'curtain':
                notes.append(f"{name}: only a curtain goes against {against}, ignored")
            else:
                spec['against'] = against
                spec['centre'] = against[:1] == 'W' and r['layer'] == 'floor'   # a weak wish, any relation outweighs it
        elif against:
            notes.append(f"{name}: against needs a wall id, {against} ignored")
        glass = next((g for g in area['windows']+area['openings'] if g['id'] == spec.get('against')), None)
        if r['layer'] == 'curtain' and not glass:
            # No against at all, or a plain wall W: there is no glass to cut the cloth to.
            notes.append(f"{name}: a curtain needs against with a window G or sliding door D id, skipped")
            del meta[name]
            continue
        if r['layer'] == 'curtain':
            # Cloth is cut to the window: a little wider than the glass, and never wider than the room at that wall.
            # The app refuses furniture under a short blind as an overlap, so a curtain takes its strip of floor at every height.
            spec['y'] = [0, height]
            lo, hi = glass['range']
            b0, b1 = (area['bounds'][0], area['bounds'][2]) if glass['side'] in 'NS' else (area['bounds'][1], area['bounds'][3])
            fit = min(w, hi-lo+60, 2*min((lo+hi)/2-b0, b1-(lo+hi)/2)-2)
            # A wall end or a column beside the window can still be in the way: narrow it until it hangs.
            while fit > max(40, hi-lo-40) and placement.place(area, [dict(spec, size=[fit, d])])['status'] != 'ok':
                fit -= 15
            if 30 <= fit < w-1:
                spec['size'], meta[name]['width'] = [fit, d], fit
        if r['layer'] == 'wall' and 'against' not in spec:
            notes.append(f"{name}: it is wall mounted and needs against with a wall id, skipped")
            del meta[name]
            continue
        facing = ref(p.get('facing'), name, 'facing')
        screen = facing in names and catalog.get(by_id.get(facing, {}).get('model'))
        asked_near = {g.get('to') for g in p.get('near') or []}
        if screen and function(m) in ('sofa', 'armchair') and function(screen) in ('tv', 'tvstand') and facing not in asked_near:
            # Nobody watches a screen from half a metre. Kept even when other distances are relaxed.
            p = dict(p, near=list(p.get('near') or [])+[dict(to=facing, cm=250, least=110, most=450)])
        if facing and facing not in names and spec.get('against', '')[:1] == 'W':
            facing = None       # against a wall the front already points into the room
        if facing and r['layer'] == 'floor':
            spec['facing'] = facing
        gaps = []
        for g in p.get('near') or []:
            to = ref(g.get('to'), name, 'near')
            if to and to[:1] != 'O':
                cm = max(0, min(400, g.get('cm', 0)))   # the app refuses overlapping furniture
                gaps.append(dict(to=to, preferredCm=cm, minCm=g['least'], maxCm=g['most'], keep=True) if 'least' in g else
                            dict(to=to, preferredCm=cm, minCm=max(0, cm-15), maxCm=cm+45))
        if gaps:
            spec['gap'] = gaps
        align = ref(p.get('align'), name, 'align')
        if align:
            spec['align'] = [dict(to=align, exact=r['layer'] == 'wall')]
        elif gaps and r['kind'] == 'table' and r['layer'] == 'floor' and gaps[0]['to'] in names:
            spec['align'] = [dict(to=gaps[0]['to'])]      # a table kept near a seat sits in front of it, not beside it
        seat = next((g['to'] for g in gaps if g['to'] in names and function(catalog.get(by_id[g['to']].get('model')) or m) == 'sofa'), None)
        if seat and function(m) == 'coffee_table':
            spec['before'] = seat
        if r['layer'] == 'wall' and on and not align:
            spec['align'] = [dict(to=on, exact=True)]
        if r['layer'] in ('rug', 'overhead'):
            if on:
                spec['on'] = dict(to=on, loose=r['layer'] == 'rug')
            else:
                notes.append(f"{name}: give on with the piece it is centred on; placed freely")
        specs.append(spec)

    # A relation to a piece that was skipped cannot be kept.
    kept = {s['piece'] for s in specs}
    for s in specs:
        for key in ('facing',):
            if s.get(key) in names and s[key] not in kept:
                del s[key]
        if 'on' in s and s['on']['to'] in names and s['on']['to'] not in kept:
            del s['on']
        for key in ('gap', 'align'):
            if key in s:
                s[key] = [r for r in s[key] if r['to'] not in names or r['to'] in kept]

    # A wall screen above something taller than its usual height moves up with it.
    raised = {}
    by = {s['piece']: s for s in specs}
    for s in specs:
        below = [by[a['to']] for a in s.get('align', []) if a['to'] in by and by[a['to']]['layer'] == 'floor']
        if s['layer'] == 'wall' and below and below[0]['y'][1]+12 > s['y'][0]:
            y0 = raised[s['piece']] = below[0]['y'][1]+15
            s['y'] = [y0, y0+s['y'][1]-s['y'][0]]
    # Nothing to solve is fine when something still rests on what is already there.
    result = placement.place(area, specs) if specs else dict(
        status='ok' if any(on in known and on[:1] == 'I' for _, on in riders) else 'none', placements=[], deviations=[], dropped=[])
    relaxed = False
    held = [s['piece'] for s in specs if 'fixed' in s]
    if result['status'] != 'ok' and held:
        return _compile(dict(job, compile={k: v for k, v in ask.items() if k != 'previous'}), swaps, left, moved)
    if result['status'] == 'blocked':
        # Distances are wishes. Try once more holding only walls, facing and clearances.
        loose = [dict(s, gap=[g if g.get('keep') else dict(to=g['to'], preferredCm=g['preferredCm'], minCm=0) for g in s['gap']])
                 if 'gap' in s else s for s in specs]
        again = placement.place(area, loose)
        if again['status'] == 'ok':
            result, relaxed = again, True
    if result['status'] == 'blocked' and len(swaps) < 3 and not quick and not _late():
        # The relations hold for a smaller model of the same kind: use it and say so.
        swap = _smaller(result.get('conflicts', []), meta, catalog, {s[0] for s in swaps})
        if swap:
            name, m = swap
            pieces = [dict(p, model=m['ref']) if p.get('id') == name else p for p in ask['pieces']]
            out = _compile(dict(job, compile=dict(ask, pieces=pieces)), swaps+((name, meta[name]['model'], m),), left, moved)
            if out['status'] == 'ok':
                return out
    stuck = [s for s in specs if s.get('against', '')[:1] == 'W' and f"{s['piece']}.against" in result.get('conflicts', [])][:3] \
        if result['status'] == 'blocked' else []
    fits = {s['piece']: _fits(area, s) for s in stuck}
    if stuck and not swaps and not left and not moved and not quick and not _late():
        # Another strategy before giving a piece up: the wall it was given cannot take it, another one can.
        for s in stuck:
            for wall in [w for w in fits[s['piece']] if s['against'] not in fits[s['piece']]][:2]:
                pieces = [dict(p, against=wall) if p.get('id') == s['piece'] else p for p in ask['pieces']]
                out = _compile(dict(job, compile=dict(ask, pieces=pieces)), (), (), ((s['piece'], s['against'], wall),))
                if out['status'] == 'ok':
                    return out
    if result['status'] == 'blocked' and not swaps and len(left) < 2 and not quick and not _late():
        # Better most of the zone than none of it: leave out the piece the conflict names, the least important first.
        named = {c.split('.')[0] for c in result.get('conflicts', [])}
        order = [s['piece'] for s in specs]
        rest = order[:0:-1] + (order[:1] if len(order) > 1 or riders else [])      # the first piece goes last, and never alone
        solid = {s['piece'] for s in specs if s['layer'] == 'floor'}       # a lamp or a rug rarely is what does not fit
        for name in sorted(rest, key=lambda n: (meta[n]['rank'] == 1, n not in named, n not in solid, -meta[n]['rank'])):
            pieces = [p for p in ask['pieces'] if p.get('id') != name]
            out = _compile(dict(job, compile=dict(ask, pieces=pieces)), (), left+((name, meta[name]['model']),), moved)
            if out['status'] == 'ok':
                return out
            if len(left) or name not in named:
                break       # a second piece is tried once, and so is one the conflict does not name
    hints = []
    if result['status'] == 'blocked':
        # Say where a piece does fit, so the next answer does not try the same wall again.
        for s in stuck:
            here = s['against'] in fits[s['piece']]
            hints.append(f"{s['piece']} alone fits against: {', '.join(fits[s['piece']]) or 'no wall, use a smaller model'}"
                         + ('' if here or not fits[s['piece']] else f". It does not fit against {s['against']}."))
    for name, old, new in moved:
        notes.append(f"{name}: it does not fit against {old}, placed against {new} instead. Keep {new} or choose another wall.")
    if held and result['status'] == 'ok':
        notes.append('Kept where the last trial put them, as you did not change them: '+', '.join(held))
    for name, m in left:
        notes.append(f"{name}: {m['ref']} {m['name']} left out, the zone has no arrangement with it. Leave it out or give it another wall or a smaller model.")
    for name, old, new in swaps:
        notes.append(f"{name}: {old['ref']} {old['name']} did not fit, replaced by the smaller {new['ref']} {new['name']}, "
                     f"{new['size'][0]:.0f} x {new['size'][1]:.0f} x {new['size'][2]:.0f}")
    actions, lines, at = [], [], {}
    if result['status'] == 'ok':
        for p in result['placements']:
            at[p['piece']] = p
            m = meta[p['piece']]['model']
            changes = [dict(field='X', value=f"{p['x']:.1f}"), dict(field='Z', value=f"{p['z']:.1f}")]
            if p['rotation']:
                changes.append(dict(field='Rotation', value=str(p['rotation'])))
            if 'width' in meta[p['piece']]:
                changes.append(dict(field='Width', value=f"{meta[p['piece']]['width']:.0f}"))
            actions.append(dict(op='add', target=_number(p['piece'], offset), source=m['ref'], changes=changes))
            b = p['box']
            lines.append(f"{p['piece']} {m['name']}: centre x {p['x']:.0f} z {p['z']:.0f}, front faces {FACES[p['rotation']]}, "
                         f"occupies x {b[0]:.0f}..{b[2]:.0f} z {b[1]:.0f}..{b[3]:.0f}")
        for name, y in raised.items():
            if name in at:
                next(a for a in actions if a['target'] == _number(name, offset))['changes'].append(dict(field='Y', value=f"{y:.0f}"))
        slots = {}
        for name, on in riders:
            host = at.get(on)
            m = meta[name]['model']
            if not host and on in known and on[:1] == 'I':
                r = next(f['box'] for f in area['fixed'] if f['id'] == on)
                # A counter along a side wall runs north to south: what rests on it turns with it, front to the room.
                b = area['bounds']
                turn = 0 if r[2]-r[0] >= r[3]-r[1] else 270 if (r[0]+r[2])/2 > (b[0]+b[2])/2 else 90
                host = dict(x=(r[0]+r[2])/2, z=(r[1]+r[3])/2, rotation=turn, box=r)
            if not host:
                notes.append(f"{name}: {m['name']} rests on a piece, give on with the id of a placed piece, skipped")
                continue
            n = slots[on] = slots.get(on, 0)+1
            # Spread along the width of the support: centre, then left and right of it.
            wide = (host['box'][2]-host['box'][0]) if host['rotation'] % 180 == 0 else (host['box'][3]-host['box'][1])
            step = (0, -1, 1, -.5, .5)[(n-1) % 5]*max(0, wide/2-m['size'][0]/2-8)*.8
            dx, dz = (step, 0) if host['rotation'] % 180 == 0 else (0, step)
            actions.append(dict(op='add', target=_number(name, offset), source=m['ref'], changes=[
                dict(field='X', value=f"{host['x']+dx:.1f}"), dict(field='Z', value=f"{host['z']+dz:.1f}"),
                *([dict(field='Rotation', value=str(host['rotation']))] if host['rotation'] else []),
                dict(field='Support', value=_number(on, offset))]))
            lines.append(f"{name} {m['name']}: on {on}")
    for f in ask.get('finishes') or []:
        material, surface = str(f.get('material') or '').split(' ')[0], f.get('surface')
        if material not in {m['ref'] for m in job.get('materials', [])}:
            notes.append(f"finish {material} is not a material id, ignored")
            continue
        targets = ask['floors'] if surface == 'floor' else sorted({s['id'] for s in area['solids'] if not s['window']
                                                                   and items[int(s['id'][1:])-1]['Kind'] == 'wall'}, key=lambda r: int(r[1:]))
        real = [t for t in targets if not items[int(t[1:])-1].get('Shell')]
        for t in real:
            actions.append(dict(op='edit', target=t, source='', changes=[dict(field='Surface.Material', value=material)]))
        if len(real) < len(targets):
            field = 'Room.FloorSurface.Material' if surface == 'floor' else 'Room.WallSurface.Material'
            actions.append(dict(op='edit', target='room', source='', changes=[dict(field=field, value=material)]))
    report = [f"SOLVER {result['status']}" + (' with distances relaxed' if relaxed else '')]
    if result['status'] == 'blocked':
        report.append('These relations cannot all hold in this zone: '+', '.join(result.get('conflicts', [])) +
                      '. Use smaller models, another wall, or fewer pieces.')
        report += hints
        if _late():
            report.append(f'The solver stopped after {LIMIT} seconds without trying every rescue. Ask for less: fewer pieces, smaller models, fewer near relations.')
    if result['status'] == 'timeout':
        report.append('No arrangement was found in time. Simplify: fewer pieces or fewer near relations.')
    report += lines
    if result.get('dropped'):
        report.append('Left out for lack of space (optional): '+', '.join(result['dropped']))
    for d in result.get('deviations', []):
        # Centring on a wall is only a tie-break: reporting it sends the next answer after something that is not wrong.
        if not d['relation'].endswith('.centre'):
            report.append(f"Not fully met: {d['relation']} is off by {d['offCm']:.0f} cm")
    report += notes
    return dict(status=result['status'], actions=actions, report='\n'.join(report), placed=sum(a['op'] == 'add' for a in actions),
                dropped=len(result.get('dropped') or []), off=sum(d['offCm'] for d in result.get('deviations', []) if not d['relation'].endswith('.centre')),
                skipped=len(notes)-len(swaps), relaxed=relaxed, swapped=len(swaps), left=len(left), moved=len(moved), held=len(held),
                at={n: dict(x=p['x'], z=p['z'], rotation=p['rotation'], model=meta[n]['model']['ref']) for n, p in at.items()})


FACES = {0: 'south', 90: 'east', 180: 'north', 270: 'west'}
