"""Zone design checks on invented rooms and an invented catalogue. No API, no Unreal."""
import json
import time
import re
import unittest
from pathlib import Path

import placement
import zone_design
from room_tools import run
from test_placement import flat, overlap

B9 = Path(__file__).resolve().parents[2]/'Content/Homeform/Data/B9.homeform.json'


def model(n, name, kind, w, d, h, **props):
    return dict(ref=f'M{n}', id='test/'+name, name=name, type=kind, size=[w, d, h], props=props)


CATALOG = [
    model(1, '布沙發 200', 'sofa', 200, 90, 80),
    model(2, '電視櫃 180', 'cabinet', 180, 40, 45),
    model(3, '壁掛電視 55 吋', 'object', 124, 6, 72, default_elevation_m=.8),
    model(4, '橡木茶几 110', 'table', 110, 55, 40),
    model(5, '織紋地毯 240', 'rug', 240, 170, 2),
    model(6, '紙球吊燈 45', 'lamp', 45, 45, 60, hanging=dict(shade_height_m=.45)),
    model(7, '米白窗簾 275', 'object', 275, 16, 260, default_elevation_m=.02),
    model(8, '抱枕 45', 'object', 45, 15, 45, rests_on_surfaces=True),
    model(9, '橡木餐桌 140', 'table', 140, 80, 75),
    model(10, '餐椅', 'chair', 45, 50, 80),
    model(11, '高電視櫃 180', 'cabinet', 180, 40, 95),
]
MATERIALS = [dict(ref='T1', name='淺橡木', label='淺橡木 wood'), dict(ref='T2', name='奶油白', label='奶油白 paint')]


def job(scene, prompt='北歐風設計客廳', **more):
    return dict(dict(scene=scene, prompt=prompt, catalog=CATALOG, materials=MATERIALS, height=280), **more)


def piece(n, m, **more):
    return dict(dict(id=f'N{n}', model=f'M{m}', against='', facing='', near=[], align='', on='', optional=False), **more)


def fields(action):
    return {c['field']: c['value'] for c in action['changes']}


class ContextTests(unittest.TestCase):
    def test_item_rooms_get_one_zone_each_and_shared_floors_merge(self):
        scene = dict(Items=flat(), Room=dict(UseDefaultShell=False, Width=10, Depth=10))
        _, groups = zone_design.zone_list(scene, '設計客廳和餐廳')
        self.assertEqual([(g['key'], g['floors']) for g in groups], [('living', ['I1']), ('dining', ['I2'])])
        scene['Items'][0]['PlanLabel'] = '客餐廳'
        scene['Items'][1]['PlanLabel'] = ''
        _, groups = zone_design.zone_list(scene, '設計客廳和餐廳')
        self.assertEqual([(g['key'], g['label']) for g in groups], [('living+dining', '客廳、餐廳')])
        self.assertEqual(zone_design.zone_list(scene, '把沙發換成藍色')[1], [])

    def test_text_names_every_id_and_where_doors_lead(self):
        scene = dict(Items=flat(), Room=dict(UseDefaultShell=False, Width=10, Depth=10))
        zone = zone_design.context(job(scene, candidates=[[m['ref']] for m in CATALOG]))[0]
        text = zone['text']
        for expected in ('W1 north wall, x 0..500, 500 cm, window G1 at x 100..300', 'sliding door', 'OPEN SIDES', 'O1 east, z 100..360, 餐廳',
                         'M1 sofa, 布沙發 200, 200 x 90 x 80, stands on the floor', 'M3 tv', 'mounted on a wall', 'M6 lamp', 'hangs from the ceiling',
                         'M7 curtain', 'M8 object', 'rests on another piece'):
            self.assertIn(expected, text)
        self.assertNotIn('餐椅', text)     # a living room is not offered dining chairs
        self.assertNotIn('C:', text)

    def test_shell_room_becomes_one_zone_with_its_openings(self):
        room = dict(UseDefaultShell=True, Width=5.4, Depth=5, CenterX=0, CenterZ=0, Height=2.8,
                    Openings=[dict(Wall='Left', IsWindow=True, Center=0, Width=1.2), dict(Wall='Back', IsWindow=False, Center=1.5, Width=.9)])
        scene = dict(Items=[], Room=room)
        items, groups = zone_design.zone_list(scene, '設計客廳')
        self.assertEqual(len(groups), 1)
        area, text = zone_design.describe(items, groups[0], 280)
        self.assertEqual([round(v) for v in area['bounds']], [-270, -250, 270, 250])
        self.assertEqual([(o['side'], o['range']) for o in area['openings']], [('N', [105, 195])])
        self.assertEqual([(g['side'], g['range']) for g in area['windows']], [('W', [-60, 60])])
        self.assertIn('no wall is drawn there', text)
        out = run(job(scene, compile=dict(floors=groups[0]['floors'], pieces=[piece(1, 1, against='W1')], finishes=[dict(surface='floor', material='T1')])))
        self.assertEqual(out['status'], 'ok', out)
        self.assertEqual(out['actions'][-1], dict(op='edit', target='room', source='', changes=[dict(field='Room.FloorSurface.Material', value='T1')]))


class CompileTests(unittest.TestCase):
    def setUp(self):
        self.scene = dict(Items=flat(), Room=dict(UseDefaultShell=False, Width=10, Depth=10))

    def compile(self, pieces, **more):
        return run(job(self.scene, compile=dict(dict(floors=['I1'], pieces=pieces), **more)))

    def test_living_room_from_relations(self):
        out = self.compile([
            piece(1, 2, against='W1'),
            piece(2, 3, against='W1', align='N1'),
            piece(3, 1, facing='N1', near=[dict(to='N4', cm=40)]),
            piece(4, 4, align='N3', near=[dict(to='N1', cm=120)]),
            piece(5, 5, on='N4'),
            piece(6, 6, on='N4'),
            piece(7, 7, against='D2'),
            piece(8, 8, on='N3'), piece(9, 8, on='N3'),
        ], finishes=[dict(surface='floor', material='T1'), dict(surface='walls', material='T2'), dict(surface='floor', material='T9')], offset=100)
        self.assertEqual(out['status'], 'ok', out['report'])
        rows = {a['target']: a for a in out['actions'] if a['op'] == 'add'}
        self.assertEqual(sorted(rows), [f'N10{n}' for n in range(1, 10)])
        at = {k: fields(a) for k, a in rows.items()}
        console, tv, sofa, table = at['N101'], at['N102'], at['N103'], at['N104']
        self.assertEqual((float(console['Z']), float(tv['Z'])), (20, 3))
        self.assertEqual(tv['X'], console['X'])
        self.assertNotIn('Y', tv)                       # the console is lower than the screen
        self.assertEqual(sofa['Rotation'], '180')
        self.assertGreater(float(sofa['Z']), float(table['Z']))
        self.assertTrue(30 <= float(sofa['Z'])-45-(float(table['Z'])+27.5) <= 85)
        self.assertEqual((at['N105']['X'], at['N105']['Z']), (table['X'], table['Z']))
        self.assertEqual((at['N106']['X'], at['N106']['Z']), (table['X'], table['Z']))
        self.assertEqual((at['N107']['Rotation'], float(at['N107']['X']), float(at['N107']['Z'])), ('90', 8, 180))
        self.assertEqual(at['N108']['Support'], 'N103')
        self.assertNotEqual(at['N108']['X'], at['N109']['X'])
        edits = [a for a in out['actions'] if a['op'] == 'edit']
        self.assertEqual(edits[0], dict(op='edit', target='I1', source='', changes=[dict(field='Surface.Material', value='T1')]))
        self.assertIn('I3', [e['target'] for e in edits])       # a plain wall of the zone
        self.assertNotIn('I4', [e['target'] for e in edits])    # not the window
        self.assertIn('T9 is not a material id', out['report'])
        self.assertIn('N3 布沙發 200: centre', out['report'])
        self.assertIn('front faces north', out['report'])
        json.dumps(out)

    def test_screen_rises_above_a_tall_console(self):
        out = self.compile([piece(1, 11, against='W1'), piece(2, 3, against='W1', on='N1')])
        tv = fields(out['actions'][1])
        self.assertEqual((tv['X'], tv['Y']), (fields(out['actions'][0])['X'], '110'))

    def test_mistakes_are_reported_and_the_rest_is_still_placed(self):
        out = self.compile([
            piece(1, 1, against='W99', facing='N7'),
            piece(2, 99),
            piece(3, 7),
            piece(4, 8, on='N2'),
            dict(id='sofa', model='M1'),
            piece(5, 4, near=[dict(to='N1', cm=40)], against='I5'),
        ])
        self.assertEqual(out['status'], 'ok')
        self.assertEqual([a['target'] for a in out['actions']], ['N1', 'N5'])
        for expected in ('N1: against W99 is not an id', 'N1: facing N7 is not an id', 'N2: M99 is not a catalogue id', 'N3: a curtain needs against',
                         'N4:', 'sofa: piece ids must be', 'N5: against I5'):
            self.assertIn(expected, out['report'])

    def test_too_much_furniture_says_which_relations_clash(self):
        out = self.compile([piece(n, 1, against='W4') for n in range(1, 4)])
        # Three sofas on a wall that takes one: the first stays, the report names the two left out.
        self.assertEqual((out['status'], len(out['actions']), out['left']), ('ok', 1, 2))
        self.assertIn('N3: M1', out['report'])
        self.assertIn('left out', out['report'])
        out = self.compile([piece(1, 1, against='W1'), piece(2, 4, near=[dict(to='N1', cm=0)], against='W3')])
        self.assertEqual(out['status'], 'ok')
        self.assertTrue(out['relaxed'])
        self.assertIn('distances relaxed', out['report'])

    def test_placed_furniture_never_collides_or_blocks_a_door(self):
        out = run(job(self.scene, '設計客廳和餐廳', compile=dict(floors=['I2'], pieces=[
            piece(1, 9), piece(2, 10, facing='N1', near=[dict(to='N1', cm=0)]), piece(3, 10, facing='N1', near=[dict(to='N1', cm=0)]),
            piece(4, 10, facing='N1', near=[dict(to='N1', cm=0)]), piece(5, 10, facing='N1', near=[dict(to='N1', cm=0)]), piece(6, 6, on='N1')])))
        self.assertEqual(out['status'], 'ok', out['report'])
        sizes = {'M9': (140, 80), 'M10': (45, 50)}
        boxes = []
        for a in out['actions'][:5]:
            f = fields(a)
            w, d = sizes[a['source']]
            if f.get('Rotation') in ('90', '270'):
                w, d = d, w
            boxes.append([float(f['X'])-w/2, float(f['Z'])-d/2, float(f['X'])+w/2, float(f['Z'])+d/2])
        area = placement.space(self.scene['Items'], ['I2'])
        for i, a in enumerate(boxes):
            self.assertFalse(any(overlap(a, o['clear']) for o in area['openings']), a)
            self.assertFalse(any(overlap(a, b) for b in boxes[i+1:]), a)


class PieceTests(unittest.TestCase):
    """Candidates are listed per piece, and a model that does not fit gives way to a smaller one."""
    def setUp(self):
        self.scene = dict(Items=flat(), Room=dict(UseDefaultShell=False, Width=10, Depth=10))
        self.catalog = CATALOG+[model(12, '布沙發 160', 'sofa', 160, 85, 80), model(13, '巨型沙發 900', 'sofa', 900, 100, 80)]

    def test_each_piece_lists_its_models_or_says_why_not(self):
        pieces = [dict(piece='sofa', label='沙發', asked=True, refs=['M13', 'M1', 'M12']),
                  dict(piece='coffee_table', label='茶几', asked=True, refs=['M4']),
                  dict(piece='curtain', label='窗簾', asked=False, refs=['M7']),
                  dict(piece='floor_lamp', label='立燈', asked=False, refs=[], reason='the catalogue has no floor lamp'),
                  dict(piece='bed', label='床', asked=False, refs=['M9'])]
        text = zone_design.context(job(self.scene, '北歐風客廳，要沙發和茶几', catalog=self.catalog, pieces=pieces))[0]['text']
        listing = text[text.index('CANDIDATES'):]
        self.assertIn('sofa 沙發, asked for. stands on the floor\n  M1 布沙發 200, 200 x 90 x 80\n  M12 布沙發 160', listing)
        self.assertNotIn('M13', listing)                       # larger than the zone
        self.assertIn('coffee table 茶几, asked for', listing)
        self.assertIn('floor lamp 立燈: none. the catalogue has no floor lamp', listing)
        self.assertNotIn('bed', listing)                       # not a living room piece and not asked for
        self.assertIn('curtain 窗簾', listing)

    def test_the_least_important_piece_is_the_one_left_out(self):
        # Two sofas on a wall for one. The later one would go, unless it is the one that matters.
        ask = dict(floors=['I1'], pieces=[piece(1, 1, against='W3', priority=3), piece(2, 1, against='W3', priority=1)])
        out = run(job(self.scene, compile=ask))
        self.assertEqual(out['status'], 'ok')
        self.assertIn('Left out for lack of space (optional): N1', out['report'])
        self.assertEqual([a['target'] for a in out['actions']], ['N2'])
        # With equal priorities it is the later one.
        out = run(job(self.scene, compile=dict(floors=['I1'], pieces=[piece(1, 1, against='W3'), piece(2, 1, against='W3')])))
        self.assertEqual([a['target'] for a in out['actions']], ['N1'])

    def test_a_piece_that_does_not_fit_its_wall_is_tried_on_another(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        kitchen = next(z for z in zone_design.context(job(scene, '設計廚房', catalog=self.catalog)) if z['key'] == 'kitchen')
        fridge = model(31, '雙門冰箱', 'object', 85, 70, 178)
        # 70 deep on the west wall reaches into the clearance of the north door, and the rest of that wall is too short.
        ask = dict(floors=kitchen['floors'], pieces=[piece(1, 31, against='W5')])
        out = run(job(scene, catalog=CATALOG+[fridge], compile=ask))
        self.assertEqual((out['status'], out['moved']), ('ok', 1))
        self.assertRegex(out['report'], r'N\d: it does not fit against W5, placed against W\d instead')

    def test_a_revision_moves_only_what_it_changes(self):
        first = [piece(1, 1, against='W3'), piece(2, 4, near=[dict(to='N1', cm=40)])]
        one = run(job(self.scene, catalog=self.catalog, compile=dict(floors=['I1'], pieces=first)))
        self.assertEqual(one['status'], 'ok')
        # The table changes, the sofa is sent again as it was.
        second = [first[0], piece(2, 4, near=[dict(to='N1', cm=60)])]
        two = run(job(self.scene, catalog=self.catalog, compile=dict(floors=['I1'], pieces=second, previous=dict(pieces=first, at=one['at']))))
        self.assertEqual((two['status'], two['held']), ('ok', 1))
        self.assertEqual(two['at']['N1'], one['at']['N1'])
        self.assertIn('Kept where the last trial put them, as you did not change them: N1', two['report'])

    def test_bedrooms_are_separate_zones_and_a_named_one_is_picked(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        zones = zone_design.context(job(scene, '全屋北歐風設計', catalog=self.catalog))
        self.assertEqual([z['key'] for z in zones], ['living', 'dining', 'entry', 'kitchen', 'bedroom', 'bedroom2', 'bedroom3'])
        self.assertEqual(len({z['label'] for z in zones}), 7)
        self.assertEqual({tuple(z['rooms']) for z in zones[4:]}, {('bedroom',)})
        # A balcony on the way to somewhere is not a balcony to design.
        self.assertEqual([z['key'] for z in zone_design.context(job(scene, '設計客廳，保留通往陽台的動線', catalog=self.catalog))], ['living'])
        self.assertIn('DAYLIGHT', zones[0]['text'])
        label = zones[5]['label']
        only = zone_design.context(job(scene, f'設計{label}', catalog=self.catalog))
        self.assertEqual([(z['key'], z['floors']) for z in only], [('bedroom', zones[5]['floors'])])

    def test_unlabelled_floors_are_guessed_from_their_size(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        for n, i in enumerate(scene['Items']):
            if i['Kind'] == 'floorzone':
                i['Name'], i['PlanLabel'] = f'floor {n}', ''
        zones = zone_design.context(job(scene, '設計客廳和臥室', catalog=self.catalog))
        self.assertEqual(zones[0]['key'], 'living')
        self.assertIn('does not label this room', zones[0]['text'])
        self.assertGreaterEqual(len([z for z in zones if z['rooms'] == ['bedroom']]), 2)
        # The largest dry room is the living room.
        sizes = {f: i['Width']*i['Depth'] for f, i in ((f'I{n}', i) for n, i in enumerate(scene['Items'], 1)) if i['Kind'] == 'floorzone'}
        self.assertEqual(max(sizes, key=sizes.get), zones[0]['floors'][0])

    def test_on_another_plan_a_sofa_keeps_its_distance_and_a_curtain_is_cut_to_the_window(self):
        scene = json.loads(B9.with_name('B03F07.homeform.json').read_text(encoding='utf-8-sig'))
        catalog = CATALOG+[model(40, '紗簾 275', 'curtain', 275, 14, 250), model(41, '雙人床', 'bed', 152, 190, 45)]
        bedroom = zone_design.context(job(scene, '設計主臥室', catalog=catalog))[0]
        self.assertEqual(bedroom['key'], 'bedroom')
        window = re.search(r'window (G\d) at z (\d+)\.\.(\d+)', bedroom['text'])
        ask = dict(floors=bedroom['floors'], pieces=[piece(1, 41, against='W4'), piece(2, 40, against=window.group(1))])
        out = run(job(scene, catalog=catalog, compile=ask))
        self.assertEqual((out['status'], out['left']), ('ok', 0))
        curtain = fields(out['actions'][1])
        # Narrower than the model, at least as wide as the glass, and on the room side of the wall.
        self.assertTrue(int(window.group(3))-int(window.group(2)) <= float(curtain['Width']) < 275)
        self.assertLess(float(curtain['X']), 395)
        # A short blind still keeps furniture off its strip of floor: the app counts the two as overlapping.
        blind = catalog+[model(42, '羅馬簾 150', 'curtain', 150, 14, 120), model(43, '矮櫃 60', 'cabinet', 60, 40, 60)]
        ask = dict(floors=bedroom['floors'], pieces=[piece(1, 42, against=window.group(1)), piece(2, 43, against='W3')])
        out = run(job(scene, catalog=blind, compile=ask))
        self.assertEqual(out['status'], 'ok', out['report'])
        self.assertGreaterEqual(abs(out['at']['N2']['z']-out['at']['N1']['z']), 75+30, out['report'])     # beside it, not under it
        # The living room is 287 cm deep with ways in on three sides. The sofa still looks at the screen from 110 cm or more.
        living = zone_design.context(job(scene, '設計客廳', catalog=catalog))[0]
        wall = re.search(r'(W\d) south wall, x 88', living['text']).group(1)
        ask = dict(floors=living['floors'], pieces=[piece(1, 2, against=wall), piece(2, 1, facing='N1')])
        out = run(job(scene, catalog=catalog, compile=ask))
        self.assertEqual((out['status'], out['left']), ('ok', 0), out['report'])
        boxes = {n: [float(v) for v in re.search(n+r' [^\n]*occupies x (-?\d+)\.\.(-?\d+) z (-?\d+)\.\.(-?\d+)', out['report']).groups()] for n in ('N1', 'N2')}
        a, b = boxes['N1'], boxes['N2']
        self.assertGreaterEqual(max(max(a[0], b[0])-min(a[1], b[1]), max(a[2], b[2])-min(a[3], b[3])), 109, out['report'])

    def test_other_arrangements_are_compared_locally_and_the_one_that_holds_is_kept(self):
        scene = json.loads(B9.with_name('B03F07.homeform.json').read_text(encoding='utf-8-sig'))
        living = zone_design.context(job(scene, '設計客廳', catalog=CATALOG))[0]
        short = re.search(r'(W\d) north wall, x 52', living['text']).group(1)      # 42 cm: nothing of 180 cm stands here
        long = re.search(r'(W\d) south wall, x 88', living['text']).group(1)
        pieces = [piece(1, 2, against=short), piece(2, 1, facing='N1')]
        ask = dict(floors=living['floors'], pieces=pieces, options=[dict(name='south wall', moves=[dict(id='N1', against=long, facing='')])])
        out = run(job(scene, catalog=CATALOG, compile=ask))
        self.assertEqual((out['status'], out['strategy'], out['strategies']), ('ok', 'south wall', 2), out['report'])
        self.assertEqual(out['pieces'][0]['against'], long)
        self.assertIn('Kept: south wall', out['report'])
        # The first arrangement stays when it is as good, and a revision compares nothing.
        same = run(job(scene, catalog=CATALOG, compile=dict(ask, pieces=[piece(1, 2, against=long), piece(2, 1, facing='N1')],
                                                             options=[dict(name='east', moves=[dict(id='N1', against='W4', facing='')])])))
        self.assertEqual(same['strategy'], 'as given', same['report'])
        again = run(job(scene, catalog=CATALOG, compile=dict(ask, pieces=out['pieces'], previous=dict(pieces=out['pieces'], at=out['at']))))
        self.assertNotIn('strategy', again)
        # ... and says so when it lands on what is already rendered, which saves a render and a review.
        self.assertTrue(again['same'])
        other = run(job(scene, catalog=CATALOG, compile=dict(ask, pieces=[piece(1, 2, against='W4'), piece(2, 1, facing='N1')],
                                                              options=[], previous=dict(pieces=out['pieces'], at=out['at']))))
        self.assertFalse(other.get('same'), other['report'])

    def test_a_column_in_the_room_offers_its_faces_as_walls(self):
        scene = json.loads(B9.with_name('B03F07.homeform.json').read_text(encoding='utf-8-sig'))
        found = 0
        for plan, zone in [(s, z) for s in (scene, json.loads(B9.read_text(encoding='utf-8-sig')))
                           for z in zone_design.context(job(s, '設計全屋', catalog=CATALOG))]:
            for wid, col, axis, at, length in re.findall(r'(W\d+) \w+ face of column (I\d+), [xz] [^ ]+ at ([xz]) (-?\d+), (\d+) cm', zone['text']):
                if int(length) < 50:
                    continue
                small = CATALOG+[model(50, '邊櫃 45', 'cabinet', 45, 30, 80)]
                out = run(job(plan, catalog=small, compile=dict(floors=zone['floors'], pieces=[piece(1, 50, against=wid)])))
                self.assertEqual(out['status'], 'ok', out['report'])
                if out['moved']:
                    continue        # a face beside a door or in a passage takes nothing, and the solver says so
                found += 1
                p = out['at']['N1']
                # Its back is on the face: 15 cm, half its depth, from it.
                self.assertAlmostEqual(abs(p[axis]-int(at)), 15, delta=1.5, msg=out['report'])
        self.assertGreater(found, 0)
        # The walls of the room keep their numbers: column faces come after them.
        living = zone_design.context(job(scene, '設計客廳', catalog=CATALOG))[0]['text']
        self.assertIn('W6 south wall, x 88', living)

    def test_a_curtain_against_a_plain_wall_is_skipped(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        zone = zone_design.context(job(scene, '設計客廳', catalog=CATALOG))[0]
        curtain = next(m['ref'][1:] for m in CATALOG if zone_design.role(m).get('layer') == 'curtain')
        ask = dict(floors=zone['floors'], pieces=[piece(1, 1, against='W1'), piece(2, curtain, against='W1')])
        out = run(job(scene, catalog=CATALOG, compile=ask))
        self.assertEqual(out['placed'], 1, out['report'])
        self.assertIn('a curtain needs against with a window G or sliding door D id', out['report'])

    def test_the_solver_gives_up_its_rescues_when_time_is_up(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        zone = zone_design.context(job(scene, '設計客廳', catalog=CATALOG))[0]
        # Three sofas facing each other in one room need rescuing. With no time for it the answer is a plain no, at once.
        ask = dict(floors=zone['floors'], pieces=[piece(1, 1, against='W1'), piece(2, 1, against='W1'), piece(3, 1, against='W1')])
        limit, zone_design.LIMIT = zone_design.LIMIT, 0
        try:
            began = time.time()
            out = run(job(scene, catalog=CATALOG, compile=ask))
        finally:
            zone_design.LIMIT = limit
        self.assertEqual(out['status'], 'blocked', out['report'])
        self.assertIn('The solver stopped after', out['report'])
        self.assertLess(time.time()-began, 60)

    def test_a_wall_says_what_already_stands_along_it(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        zones = zone_design.context(job(scene, '設計廚房', catalog=self.catalog))
        text = zones[0]['text']
        self.assertEqual(zones[0]['key'], 'kitchen')
        self.assertRegex(text, r'east wall, z 19\.\.274, 255 cm, I\d+ stands at z 19\.\.274, longest free stretch 0 cm')
        self.assertRegex(text, r'south wall, [^\n]*longest free stretch 1[67]\d cm')

    def test_an_unusual_piece_is_offered_only_when_there_is_one_zone(self):
        pieces = [dict(piece='bed', label='床', asked=True, refs=['M9']), dict(piece='sofa', label='沙發', asked=False, refs=['M1'])]
        one = zone_design.context(job(self.scene, '客廳放一張床', catalog=self.catalog, pieces=pieces))
        self.assertIn('bed 床, asked for', one[0]['text'])
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        many = zone_design.context(job(scene, '客廳、餐廳、玄關和廚房都要設計，還要一張床', catalog=self.catalog, pieces=pieces))
        self.assertEqual(len(many), 4)
        self.assertFalse(any('bed' in z['text'] for z in many))
        self.assertIn('sofa 沙發', many[0]['text'])

    def test_a_sofa_too_wide_for_its_wall_is_replaced_by_a_smaller_one(self):
        # Two 200 cm sofas on a 380 cm wall.
        ask = dict(floors=['I1'], pieces=[piece(1, 1, against='W3'), piece(2, 1, against='W3')])
        out = run(job(self.scene, catalog=self.catalog, compile=ask))
        self.assertEqual((out['status'], out['swapped']), ('ok', 1))
        self.assertEqual(out['actions'][0]['source'], 'M12')
        self.assertIn('N1: M1 布沙發 200 did not fit, replaced by the smaller M12 布沙發 160', out['report'])
        # Without a smaller model of the same kind the second sofa is left out, and the answer says so.
        out = run(job(self.scene, compile=ask))
        self.assertEqual((out['status'], out['swapped'], out['left'], len(out['actions'])), ('ok', 0, 1, 1))
        self.assertIn('N2: M1 布沙發 200 left out', out['report'])

    def test_a_piece_that_fits_no_place_on_its_wall_is_told_where_it_fits(self):
        # The only piece cannot be left out: the answer names the walls that take it.
        out = run(job(self.scene, catalog=[self.catalog[-1]], compile=dict(floors=['I1'], pieces=[piece(1, 13, against='W3')])))
        self.assertEqual(out['status'], 'blocked')
        self.assertIn('N1 alone fits against: no wall, use a smaller model', out['report'])

    def test_furniture_stands_against_the_face_of_a_wall_drawn_on_the_floor(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        kitchen = next(z for z in zone_design.context(job(scene, '設計廚房', catalog=self.catalog)) if z['key'] == 'kitchen')
        west = next(w for w in zone_design.placement.space(zone_design.scene_items(scene), kitchen['floors'])['walls'] if w['side'] == 'W')
        self.assertEqual((west['edge'], west['at']), (265, 277))
        ask = dict(floors=kitchen['floors'], pieces=[piece(1, 30, against=west['id'])])
        out = run(job(scene, catalog=CATALOG+[model(30, '邊櫃 60', 'cabinet', 60, 40, 80)], compile=ask))
        self.assertEqual(out['status'], 'ok')
        self.assertIn('occupies x 277..317', out['report'])


class KitchenTests(unittest.TestCase):
    def test_counter_keeps_an_aisle_and_the_hood_hangs_over_the_cooktop(self):
        catalog = CATALOG+[model(20, '廚房下櫃（含水槽）', 'cabinet', 225, 60, 90), model(21, '雙門冰箱', 'object', 91, 72, 178),
                           model(22, '三口瓦斯爐', 'cooktop', 86, 45, 4, rests_on_surfaces=True, default_elevation_m=.86),
                           model(23, '抽油煙機', 'object', 92, 42, 75, default_elevation_m=1.42), model(24, '中島櫃', 'cabinet', 128, 68, 92)]
        self.assertEqual([zone_design.function(m) for m in catalog[-5:]], ['counter', 'fridge', 'cooktop', 'hood', 'counter'])
        self.assertEqual(zone_design.role(catalog[-5])['clear'], dict(front=90))
        scene = dict(Items=flat(), Room=dict(UseDefaultShell=False, Width=10, Depth=10))
        out = run(job(scene, catalog=catalog, compile=dict(floors=['I1'], pieces=[
            piece(1, 20, against='W1'), piece(2, 22, on='N1'), piece(3, 23, against='W1', on='N2'), piece(4, 21, against='W3'),
            piece(5, 24, facing='N1', near=[dict(to='N1', cm=100)])])))
        self.assertEqual(out['status'], 'ok', out['report'])
        at = {a['target']: fields(a) for a in out['actions']}
        self.assertEqual(at['N2']['Support'], 'N1')
        self.assertEqual(at['N3']['X'], at['N1']['X'])                       # over the cooktop, which sits at the middle of the counter
        counter, island = (placement.rect(dict(X=float(at[n]['X'])/100, Z=float(at[n]['Z'])/100, Width=w/100, Depth=d/100,
                                               Rotation=0)) for n, w, d in (('N1', 225, 60), ('N5', 128, 68)))
        self.assertGreaterEqual(island[1]-counter[3], 90)                     # the aisle in front of the counter


class ShippedLayoutTests(unittest.TestCase):
    def test_b9_zones_are_found_without_reading_the_case(self):
        scene = json.loads(B9.read_text(encoding='utf-8-sig'))
        zones = zone_design.context(job(scene, '設計客廳、餐廳、玄關和廚房', candidates=[[m['ref']] for m in CATALOG]))
        self.assertEqual([z['key'] for z in zones], ['living', 'dining', 'entry', 'kitchen'])
        living = zones[0]['text']
        self.assertIn('D1 west sliding door, z 185..402, to 陽台', living)   # its threshold strip is not a floor of the zone
        self.assertIn('OPEN SIDES', living)
        self.assertNotIn('北歐日光', json.dumps(zones, ensure_ascii=False))


if __name__ == '__main__':
    unittest.main()
