"""One zone at a time: what the model is told about it, and how the relations it answers become actions.

Reads the scene and the catalogue. Never returns a project, a path or a command.
"""
import math

import placement
from design_agent import AREAS, ZH, box, requested, zones as labelled
from visual_library import PIECES, ROOMS, ZONE_PIECES, asked, function, kind as category

SIDE = dict(N='north', S='south', W='west', E='east')
LIBRARY = dict(living='living room', dining='dining room', entry='entryway', kitchen='kitchen')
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
    groups = []
    for room in rooms:
        floors = [f['floor'] for f in found[room]] or ([] if marked else shell)
        if not floors:
            continue
        for g in groups:
            if set(g['floors']) & set(floors):
                g['rooms'].append(room)
                g['floors'] = sorted(set(g['floors']) | set(floors), key=lambda f: int(f[1:]))
                break
        else:
            groups.append(dict(rooms=[room], floors=floors))
    for g in groups:
        g.update(key='+'.join(g['rooms']), label='、'.join(ZH[r] for r in g['rooms']))
    return items, groups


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
    if area['holes']:
        lines.append('Not part of the zone: '+'; '.join(f"x {h[0]:.0f}..{h[2]:.0f} z {h[1]:.0f}..{h[3]:.0f}" for h in area['holes']))
    lines.append('WALLS id, side, where, free length')
    for w in area['walls']:
        glass = [g for g in area['windows'] if g['side'] == w['side'] and g['at'] == w['edge'] and g['range'][0] >= w['range'][0]-.1 and g['range'][1] <= w['range'][1]+.1]
        note = ''.join(f", window {g['id']} at {_run(g)}" for g in glass)
        shell = all(items[int(s['id'][1:])-1].get('Name', '').startswith('房間') for s in area['solids']
                    if _touches(s['box'], w)) and any(_touches(s['box'], w) for s in area['solids'])
        note += _taken(w, area['fixed'])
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


def compile_zone(job, swaps=(), left=()):
    """Relations for one zone in, an action list and a report out. Nothing is written anywhere."""
    ask = job['compile']
    items = scene_items(job['scene'])
    catalog = {m['ref']: m for m in job['catalog']}
    height, offset = job['height'], ask.get('offset', 0)
    area = placement.space(items, ask['floors'])
    known = {w['id'] for w in area['walls']+area['openings']+area['windows']+area['open']} | {f['id'] for f in area['fixed']}
    notes, specs, meta, riders = [], [], {}, []
    wanted = [p for p in ask['pieces'] if p.get('id')]
    names = {p['id'] for p in wanted}

    def ref(value, piece, what):
        if not value:
            return None
        if value in names and value != piece or value in known:
            return value
        notes.append(f"{piece}: {what} {value} is not an id of this zone, ignored")
        return None

    # What rests on a piece is not solved itself: something hung over it lines up with its support.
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
        spec = dict(piece=name, size=[w, d], layer=r['layer'], y=[y0, y0+h], optional=bool(p.get('optional')))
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
        if r['layer'] == 'curtain' and 'against' not in spec:
            notes.append(f"{name}: a curtain needs against with a window G or sliding door D id, skipped")
            del meta[name]
            continue
        if r['layer'] == 'wall' and 'against' not in spec:
            notes.append(f"{name}: it is wall mounted and needs against with a wall id, skipped")
            del meta[name]
            continue
        facing = ref(p.get('facing'), name, 'facing')
        if facing and facing not in names and spec.get('against', '')[:1] == 'W':
            facing = None       # against a wall the front already points into the room
        if facing and r['layer'] == 'floor':
            spec['facing'] = facing
        gaps = []
        for g in p.get('near') or []:
            to = ref(g.get('to'), name, 'near')
            if to and to[:1] != 'O':
                cm = max(0, min(400, g.get('cm', 0)))   # the app refuses overlapping furniture
                gaps.append(dict(to=to, preferredCm=cm, minCm=max(0, cm-15), maxCm=cm+45))
        if gaps:
            spec['gap'] = gaps
        align = ref(p.get('align'), name, 'align')
        if align:
            spec['align'] = [dict(to=align, exact=r['layer'] == 'wall')]
        elif gaps and r['kind'] == 'table' and r['layer'] == 'floor' and gaps[0]['to'] in names:
            spec['align'] = [dict(to=gaps[0]['to'])]      # a table kept near a seat sits in front of it, not beside it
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
    if result['status'] == 'blocked':
        # Distances are wishes. Try once more holding only walls, facing and clearances.
        loose = [dict(s, gap=[dict(to=g['to'], preferredCm=g['preferredCm'], minCm=0) for g in s['gap']]) if 'gap' in s else s for s in specs]
        again = placement.place(area, loose)
        if again['status'] == 'ok':
            result, relaxed = again, True
    if result['status'] == 'blocked' and len(swaps) < 3:
        # The relations hold for a smaller model of the same kind: use it and say so.
        swap = _smaller(result.get('conflicts', []), meta, catalog, {s[0] for s in swaps})
        if swap:
            name, m = swap
            pieces = [dict(p, model=m['ref']) if p.get('id') == name else p for p in ask['pieces']]
            out = compile_zone(dict(job, compile=dict(ask, pieces=pieces)), swaps+((name, meta[name]['model'], m),), left)
            if out['status'] == 'ok':
                return out
    if result['status'] == 'blocked' and not swaps and len(left) < 2:
        # Better most of the zone than none of it: leave out the piece the conflict names, the least important first.
        named = {c.split('.')[0] for c in result.get('conflicts', [])}
        order = [s['piece'] for s in specs]
        rest = order[:0:-1] + (order[:1] if len(order) > 1 or riders else [])      # the first piece goes last, and never alone
        solid = {s['piece'] for s in specs if s['layer'] == 'floor'}       # a lamp or a rug rarely is what does not fit
        for name in sorted(rest, key=lambda n: (n not in named, n not in solid)):
            pieces = [p for p in ask['pieces'] if p.get('id') != name]
            out = compile_zone(dict(job, compile=dict(ask, pieces=pieces)), (), left+((name, meta[name]['model']),))
            if out['status'] == 'ok':
                return out
            if len(left) or name not in named:
                break       # a second piece is tried once, and so is one the conflict does not name
    hints = []
    if result['status'] == 'blocked':
        # Say where a piece does fit, so the next answer does not try the same wall again.
        for s in [s for s in specs if s.get('against', '')[:1] == 'W' and f"{s['piece']}.against" in result.get('conflicts', [])][:3]:
            alone = {k: v for k, v in s.items() if k in ('piece', 'size', 'layer', 'y', 'clear')}
            fits = [w['id'] for w in area['walls'] if placement.place(area, [dict(alone, against=w['id'])])['status'] == 'ok']
            here = s['against'] in fits
            hints.append(f"{s['piece']} alone fits against: {', '.join(fits) or 'no wall, use a smaller model'}"
                         + ('' if here or not fits else f". It does not fit against {s['against']}."))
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
        material, surface = f.get('material', ''), f.get('surface')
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
    if result['status'] == 'timeout':
        report.append('No arrangement was found in time. Simplify: fewer pieces or fewer near relations.')
    report += lines
    if result.get('dropped'):
        report.append('Left out for lack of space (optional): '+', '.join(result['dropped']))
    for d in result.get('deviations', []):
        report.append(f"Not fully met: {d['relation']} is off by {d['offCm']:.0f} cm")
    report += notes
    return dict(status=result['status'], actions=actions, report='\n'.join(report), placed=sum(a['op'] == 'add' for a in actions),
                skipped=len(notes)-len(swaps), relaxed=relaxed, swapped=len(swaps), left=len(left))


FACES = {0: 'south', 90: 'east', 180: 'north', 270: 'west'}
