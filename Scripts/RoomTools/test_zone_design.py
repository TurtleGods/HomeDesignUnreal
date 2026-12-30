"""Zone design checks on invented rooms and an invented catalogue. No API, no Unreal."""
import json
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
        self.assertEqual((out['status'], out['actions']), ('blocked', []))
        self.assertIn('N1.against', out['report'])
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

    def test_a_sofa_too_wide_for_its_wall_is_replaced_by_a_smaller_one(self):
        # Two 200 cm sofas on a 380 cm wall.
        ask = dict(floors=['I1'], pieces=[piece(1, 1, against='W3'), piece(2, 1, against='W3')])
        out = run(job(self.scene, catalog=self.catalog, compile=ask))
        self.assertEqual((out['status'], out['swapped']), ('ok', 1))
        self.assertEqual(out['actions'][0]['source'], 'M12')
        self.assertIn('N1: M1 布沙發 200 did not fit, replaced by the smaller M12 布沙發 160', out['report'])
        # Without a smaller model of the same kind it stays blocked.
        out = run(job(self.scene, compile=ask))
        self.assertEqual((out['status'], out['swapped']), ('blocked', 0))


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
