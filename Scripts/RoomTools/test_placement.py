"""Placement checks. The flat below is invented for these tests. B09 is only read to see whether
relations can describe a finished design. No API."""
import json
import math
import unittest
from pathlib import Path

from placement import FRONT, SLIDING_OPEN, _solve, changes, describe, passage, place, rect, space

CASE = Path(__file__).resolve().parents[2]/'Content/Homeform/Data/DesignCases/B09-NordicDaylight/case.json'


def item(kind, name, box, **more):
    l, t, r, u = box
    return dict(dict(Kind=kind, Name=name, X=(l+r)/200, Z=(t+u)/200, Width=(r-l)/100, Depth=(u-t)/100, Height=2.8, Rotation=0), **more)


def flat():
    """An L-shaped living and dining room: I1 living 500 x 360, I2 dining 300 x 260 to its east."""
    return [
        item('floorzone', 'living', [0, 0, 500, 360], PlanLabel='客廳'),
        item('floorzone', 'dining', [500, 100, 800, 360], PlanLabel='餐廳'),
        item('wall', 'north a', [0, -15, 100, 0]),
        item('windowwall', 'north window', [100, -15, 300, 0]),
        item('wall', 'north b', [300, -15, 500, 0]),
        item('wall', 'step', [500, 0, 515, 100]),
        item('wall', 'dining north', [500, 85, 800, 100]),
        item('wall', 'east a', [800, 100, 815, 150]),
        item('doorway', 'kitchen door', [800, 150, 815, 240]),
        item('wall', 'east b', [800, 240, 815, 360]),
        item('wall', 'south a', [0, 360, 380, 375]),
        item('doorway', 'front door', [380, 360, 470, 375]),
        item('wall', 'south b', [470, 360, 800, 375]),
        item('wall', 'west a', [-15, 0, 0, 60]),
        item('slidingdoor', 'balcony door', [-15, 60, 0, 300]),
        item('wall', 'west b', [-15, 300, 0, 360]),
    ]


def overlap(a, b):
    return min(a[2], b[2])-max(a[0], b[0]) > .2 and min(a[3], b[3])-max(a[1], b[1]) > .2


LIVING = [
    dict(piece='console', size=[180, 40], against='W1', centre=True),
    dict(piece='tv', size=[146, 6], layer='wall', against='W1', align=[dict(to='console', axis='x', exact=True)]),
    dict(piece='sofa', size=[200, 90], facing='console', gap=[dict(to='table', preferredCm=40, minCm=30)]),
    dict(piece='table', size=[110, 55], rotation=[0], align=[dict(to='sofa', axis='x')]),
    dict(piece='rug', size=[240, 170], layer='rug', rotation=[0], on=dict(to='table')),
    dict(piece='armchair', size=[75, 80], facing='table', gap=[dict(to='table', preferredCm=45, minCm=30)],
         align=[dict(to='table', axis='z')], optional=True),
]
DINING = [
    dict(piece='dtable', size=[140, 80], rotation=[0], gap=[dict(to='W2', preferredCm=90, minCm=75)]),
    dict(piece='chair1', size=[45, 50], facing='dtable', clear=dict(back=45),
         gap=[dict(to='dtable', preferredCm=-15, minCm=-25, maxCm=5)], align=[dict(to='dtable', axis='x')]),
    dict(piece='chair2', size=[45, 50], facing='dtable', clear=dict(back=45),
         gap=[dict(to='dtable', preferredCm=-15, minCm=-25, maxCm=5)], align=[dict(to='dtable', axis='x')]),
    dict(piece='lamp', size=[30, 30], layer='overhead', on=dict(to='dtable')),
]


class SpaceTests(unittest.TestCase):
    def test_walls_doors_and_open_sides(self):
        area = space(flat(), ['I1', 'I2'])
        self.assertEqual([round(v) for v in area['bounds']], [0, 0, 800, 360])
        self.assertEqual(area['holes'], [[500, 0, 800, 100]])
        north = [w for w in area['walls'] if w['side'] == 'N']
        self.assertEqual([(w['id'], w['range'], w['windowCm']) for w in north], [('W1', [0, 500], 200), ('W2', [500, 800], 0)])
        self.assertEqual([(o['item'], o['side'], o['sliding']) for o in area['openings']],
                         [('I9', 'E', False), ('I12', 'S', False), ('I15', 'W', True)])
        self.assertEqual(area['open'], [])
        only = space(flat(), ['I1'])
        self.assertEqual([(g['id'], g['side'], g['range']) for g in only['open']], [('O1', 'E', [100, 360])])
        text = json.dumps(describe(only))
        self.assertIn('"windowCm": 200', text)
        self.assertNotIn('north window', text)

    def test_standing_furniture_is_an_obstacle_unless_being_moved(self):
        items = flat()+[item('model', 'old sofa', [100, 250, 300, 340], Height=.8, Properties=dict(type='sofa')),
                        item('model', 'rug', [100, 100, 300, 240], Height=.02, Properties=dict(type='rug'))]
        self.assertEqual([f['id'] for f in space(items, ['I1'])['fixed']], ['I17'])
        self.assertEqual(space(items, ['I1'], movable=['I17'])['fixed'], [])


class PlaceTests(unittest.TestCase):
    def setUp(self):
        self.area = space(flat(), ['I1', 'I2'])

    def test_living_and_dining(self):
        result = place(self.area, LIVING+DINING)
        self.assertEqual(result['status'], 'ok', result)
        at = {p['piece']: p for p in result['placements']}
        self.assertEqual(result['dropped'], [])
        # Back on the wall, inside its length, and the television straight above the console.
        self.assertEqual(at['console']['rotation'], 0)
        self.assertAlmostEqual(at['console']['box'][1], 0)
        self.assertAlmostEqual(at['tv']['x'], at['console']['x'])
        # The sofa looks at the console from the other side of the table.
        self.assertEqual(at['sofa']['rotation'], 180)
        self.assertLess(abs(at['sofa']['x']-at['console']['x']), 5)
        self.assertGreater(at['sofa']['z'], at['table']['z'])
        gap = at['sofa']['box'][1]-at['table']['box'][3]
        self.assertTrue(30 <= gap <= 50, gap)
        self.assertEqual((at['rug']['x'], at['rug']['z']), (at['table']['x'], at['table']['z']))
        # Chairs face the table from both sides and are tucked slightly under it.
        self.assertEqual({at['chair1']['rotation'], at['chair2']['rotation']}, {0, 180})
        floor = [p for p in result['placements'] if p['layer'] == 'floor']
        tucked = {frozenset(('chair1', 'dtable')), frozenset(('chair2', 'dtable'))}
        for i, a in enumerate(floor):
            self.assertTrue(any(r[0]-.1 <= a['box'][0] and a['box'][2] <= r[2]+.1 and r[1]-.1 <= a['box'][1] and a['box'][3] <= r[3]+.1
                                for r in self.area['floors']+[[0, 100, 800, 360]]), a)
            self.assertFalse(overlap(a['box'], self.area['holes'][0]), a)
            for o in self.area['openings']:
                if not o['sliding']:
                    self.assertFalse(overlap(a['box'], o['clear']), (a, o['id']))
            for b in floor[i+1:]:
                if frozenset((a['piece'], b['piece'])) not in tucked:
                    self.assertFalse(overlap(a['box'], b['box']), (a['piece'], b['piece']))
        self.assertEqual(passage(self.area, result['placements'])['unreachable'], [])
        self.assertEqual(changes(result)['sofa'][2], dict(field='Rotation', value='180'))

    def test_sliding_door_keeps_one_end_usable(self):
        door = next(o for o in self.area['openings'] if o['sliding'])
        plant = dict(piece='plant', size=[50, 50], against=next(w['id'] for w in self.area['walls'] if w['side'] == 'W' and w['range'][0] < 60),
                     gap=[dict(to=door['id'], preferredCm=-40, minCm=-50)])
        result = place(self.area, [plant])
        self.assertEqual(result['status'], 'ok', result)
        box = result['placements'][0]['box']
        covered = max(0, min(box[3], door['range'][1])-max(box[1], door['range'][0]))
        self.assertLessEqual(covered, door['range'][1]-door['range'][0]-SLIDING_OPEN)

    def test_reserves_a_passage_when_the_first_answer_closes_one(self):
        hall = [item('floorzone', 'hall', [0, 0, 300, 500]), item('wall', 'n1', [0, -15, 100, 0]), item('doorway', 'n door', [100, -15, 200, 0]),
                item('wall', 'n2', [200, -15, 300, 0]), item('wall', 's1', [0, 500, 100, 515]), item('doorway', 's door', [100, 500, 200, 515]),
                item('wall', 's2', [200, 500, 300, 515]), item('wall', 'w', [-15, 0, 0, 500]), item('wall', 'e', [300, 0, 315, 500])]
        area = space(hall, ['I1'])
        bench = [dict(piece='bench', size=[220, 60], rotation=[0], align=[dict(to='D1', axis='x'), dict(to='W3', axis='z')])]
        first = _solve(area, bench, [], 5)
        self.assertEqual(len(passage(area, first['placements'])['unreachable']), 1)
        result = place(area, bench)
        self.assertEqual(result['status'], 'ok', result)
        self.assertTrue(result['lanes'])
        self.assertEqual(passage(area, result['placements'])['unreachable'], [])
        box = result['placements'][0]['box']
        self.assertGreaterEqual(max(box[0], 300-box[2]), 65)

    def test_impossible_names_the_relation_and_drops_only_what_is_optional(self):
        short = next(w for w in self.area['walls'] if w['side'] == 'E' and w['length'] <= 100)
        wide = dict(piece='wardrobe', size=[260, 60], against=short['id'])
        result = place(self.area, [wide])
        self.assertEqual(result['status'], 'blocked')
        self.assertEqual(result['conflicts'], ['wardrobe.against'])
        result = place(self.area, [dict(wide, optional=True), dict(piece='stool', size=[40, 40], gap=[dict(to='wardrobe', preferredCm=10)])])
        self.assertEqual(result['status'], 'ok', result)
        self.assertEqual(result['dropped'], ['wardrobe'])
        self.assertEqual([p['piece'] for p in result['placements']], ['stool'])

    def test_timeout_is_not_reported_as_impossible(self):
        many = [dict(piece=f'c{n}', size=[60, 60], gap=[dict(to=f'c{(n+1) % 14}', preferredCm=20)]) for n in range(14)]
        self.assertEqual(place(self.area, many, seconds=.001)['status'], 'timeout')

    def test_worker_entry(self):
        from room_tools import run
        job = dict(scene=dict(Items=flat()), place=dict(floors=['I1']))
        self.assertEqual(set(run(job)), {'space'})
        job['place']['pieces'] = [dict(piece='N1', size=[180, 40], against='W1')]
        out = run(job)
        self.assertEqual(out['result']['status'], 'ok')
        self.assertEqual(out['changes']['N1'][1], dict(field='Z', value='20.0'))
        json.dumps(out)

    def test_unknown_reference_is_invalid(self):
        self.assertEqual(place(self.area, [dict(piece='a', size=[50, 50], against='W99')])['status'], 'invalid')
        self.assertEqual(place(self.area, [dict(piece='a', size=[50, 50], facing='nobody')])['status'], 'invalid')


def describe_scene(items, floors, refs):
    """Write a finished arrangement down as relations only: which wall, what it faces, how far from its neighbours."""
    area = space(items, floors, movable=refs)
    boxes = {r: rect(items[int(r[1:])-1]) for r in refs}
    turn = {r: round(math.degrees(items[int(r[1:])-1].get('Rotation', 0))) % 360 for r in refs}
    things = dict(boxes)
    things.update({s['id']: s['box'] for s in area['solids']})

    def apart(a, b):
        return max(max(a[0]-b[2], b[0]-a[2]), max(a[1]-b[3], b[1]-a[3]))

    pieces = []
    for r in refs:
        b, it = boxes[r], items[int(r[1:])-1]
        piece = dict(piece=r, size=[it['Width']*100, it['Depth']*100], rotation=[turn[r]])
        fx, fz = FRONT[turn[r]]
        for w in area['walls']:
            back = dict(N=b[1], S=b[3], W=b[0], E=b[2])[w['side']]
            lo, hi = (b[0], b[2]) if w['side'] in 'NS' else (b[1], b[3])
            if FRONT[dict(N=0, W=90, S=180, E=270)[w['side']]] == (fx, fz) and abs(back-w['at']) <= 8 and w['range'][0]-1 <= lo and hi <= w['range'][1]+1:
                piece.update(against=w['id'], offsetCm=round(abs(back-w['at']), 1))
                del piece['rotation']
        cx, cz = (b[0]+b[2])/2, (b[1]+b[3])/2
        ahead = []
        for o in refs:
            ox, oz = (boxes[o][0]+boxes[o][2])/2, (boxes[o][1]+boxes[o][3])/2
            forward, side = (ox-cx)*fx+(oz-cz)*fz, abs((ox-cx)*fz-(oz-cz)*fx)
            if o != r and forward > 10 and side <= 30:
                ahead.append((forward, o))
        if ahead:
            piece['facing'] = min(ahead)[1]
        near = sorted((apart(b, box), o) for o, box in things.items() if o != r)
        # Its closest neighbours, and always the closest two parts of the building, so a group cannot drift as a whole.
        near = near[:2]+[n for n in near[2:] if n[1] not in boxes][:2]
        piece['gap'] = [dict(to=o, preferredCm=round(d, 1), minCm=min(0, round(d, 1)-2)) for d, o in near if d <= 200]
        pieces.append(piece)
    return area, pieces, boxes


class ExpressivenessTests(unittest.TestCase):
    """Not a generation test. It asks whether the relation format can say what a good design looks like."""

    def test_b09_living_and_dining_survive_a_round_trip(self):
        case = json.loads(CASE.read_text(encoding='utf-8'))
        items = case['result']
        floors = ['I10', 'I11']
        zone = [rect(items[9]), rect(items[10])]
        refs = []
        for n, it in enumerate(items, 1):
            b = rect(it)
            x, z = (b[0]+b[2])/2, (b[1]+b[3])/2
            stands = it['Kind'] == 'model' and it.get('Y', 0) <= .3 and it['Height'] >= .08 and min(it['Width'], it['Depth']) > .16
            if stands and (it.get('Properties') or {}).get('type') not in ('rug', 'lamp') and any(r[0] <= x <= r[2] and r[1] <= z <= r[3] for r in zone):
                refs.append(f'I{n}')
        self.assertGreaterEqual(len(refs), 8)
        area, pieces, boxes = describe_scene(items, floors, refs)
        for p in pieces:
            self.assertFalse({'x', 'z', 'fixed'} & set(p))
        result = place(area, pieces, seconds=10)
        self.assertEqual(result['status'], 'ok', result)
        moved = {p['piece']: max(abs(p['box'][k]-boxes[p['piece']][k]) for k in range(4)) for p in result['placements']}
        self.assertLessEqual(max(moved.values()), 15, moved)


if __name__ == '__main__':
    unittest.main()
