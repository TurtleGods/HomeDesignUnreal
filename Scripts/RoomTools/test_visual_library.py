"""Offline integration using only synthetic thumbnails and an ephemeral database."""
import base64
import sqlite3
import tempfile
import unittest
from pathlib import Path

import cv2
import numpy as np

import visual_library
from visual_library import asked, design_terms, finishes, function, Encoder, board, foreground, retrieve, shortlist, sync


def png(color):
    image = np.full((256,256,3),(237,242,244),np.uint8)
    cv2.rectangle(image,(30,64),(226,190),color,-1)
    return cv2.imencode('.png',image)[1].tobytes()


class LibraryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.encoder = Encoder(Path(__file__).resolve().parents[2]/'Saved/RoomTools/clip-b32')

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.cache = Path(folder.name)
        self.db = sqlite3.connect(':memory:')
        self.addCleanup(self.db.close)
        self.items = []
        for i, color in enumerate([(30,30,215),(190,50,40),(25,200,40),(30,30,40)]):
            name = f'{i}.png'
            (self.cache/name).write_bytes(png(color))
            self.items.append(dict(id=f'pack/{i}',name='chair',png=name,ref=f'M{i+1}',type='chair',size=[50,45,90]))

    def update(self):
        return sync(self.db,self.items,self.encoder,self.cache)

    def test_incremental(self):
        self.assertEqual(self.update()['updated'],4)
        self.items[0]['ref']='M101'
        self.assertEqual(self.update()['reused'],4)
        (self.cache/'0.png').write_bytes(png((10,245,30)))
        self.items.pop()
        result = self.update()
        self.assertEqual((result['updated'],result['removed'],result['reused']),(1,1,2))
        (self.cache/'1.png').write_bytes(b'broken')
        self.assertEqual(self.update()['indexed'],2)

    def test_candidates(self):
        self.update()
        ref = base64.b64encode(png((30,30,215))).decode()
        job = dict(catalog=self.items,areas=[[450,300]],height=280,images=[ref,'not-a-reference'],references=1)
        picks = shortlist(self.db,job,self.encoder)
        self.assertEqual(len(picks),3)
        self.assertEqual(picks[0][1]['ref'],'M1')
        result = board(picks,self.cache)
        self.assertEqual(len(result['candidates']),3)
        self.assertTrue(base64.b64decode(result['board']).startswith(b'\xff\xd8'))
        job['height']=50
        self.assertFalse(shortlist(self.db,job,self.encoder))

    def test_text_only_and_review(self):
        prompt='使用現有家具與材質，設計北歐風客餐廳，淺橡木暖白色'
        style, areas = design_terms(prompt)
        self.assertIn('Scandinavian',style)
        self.assertEqual(areas,['living room','dining room'])
        self.assertIn('kitchen',design_terms(prompt+' 廚房')[1])
        for i,item in enumerate(self.items):
            item.update(type='table',size=[90,60,38 if i==3 else 75])
        self.update()
        job=dict(prompt=prompt,catalog=self.items,areas=[[418,294]],height=330,images=[],references=0,
                 materials=[dict(ref='T1',name='霧黑',label='霧黑'),dict(ref='T7',name='淺橡木',label='淺橡木')])
        self.assertEqual(finishes(job)[0][0],'T7')
        a=shortlist(self.db,job,self.encoder)
        self.assertEqual([r[1]['size'][2] for r in a[:2]],[38,75])
        job['images']=['trial render must not be read as a reference']
        self.assertEqual(a,shortlist(self.db,job,self.encoder))

    def test_kitchen_and_finish_priority(self):
        self.items[0].update(name='雙門冰箱',type='other')
        self.items[1].update(name='床',type='bed')
        self.items[2].update(name='收納櫃',type='storage')
        self.update()
        job=dict(prompt='用淺橡木佈置客餐廳和廚房',catalog=self.items,areas=[[418,294]],height=330,
                 images=[],references=0,materials=[dict(ref='T2',name='北歐灰橡木',label='北歐灰橡木'),
                                                dict(ref='T3',name='淺橡木',label='淺橡木')])
        self.assertEqual(finishes(job)[0][0],'T3')
        kinds={m['kind'] for _,_,m in shortlist(self.db,job,self.encoder)}
        self.assertEqual(kinds,{'appliance','cabinet','chair'})

    def test_foreground(self):
        image = cv2.imdecode(np.frombuffer(png((120,80,40)),np.uint8),1)
        crop,color = foreground(image)
        self.assertEqual(crop.shape[:2],(127,197))
        self.assertEqual(color,[120,80,40])


    def test_function_comes_from_class_defaults_and_single_notes(self):
        def item(name, kind, w, d, h, **props):
            return dict(id='pack/'+name, name=name, type=kind, size=[w, d, h], props=props)
        self.assertEqual([function(i) for i in (
            item('布沙發', 'sofa', 200, 90, 80), item('單人沙發', 'sofa', 70, 90, 75), item('橡木桌', 'table', 110, 55, 38),
            item('圓桌', 'table', 105, 105, 75), item('白色書桌', 'table', 140, 50, 75), item('邊桌', 'table', 40, 40, 55),
            item('紙球吊燈', 'lamp', 45, 45, 85, ceiling_offset_m=0), item('折臂落地燈', 'lamp', 80, 28, 182),
            item('上照式間接燈槽', 'lamp', 240, 16, 8), item('壁掛冷氣', 'object', 84, 27, 32), item('布抱枕', 'object', 45, 15, 45),
            item('雙人長板凳', 'sofa', 100, 35, 45))],
            ['sofa', 'armchair', 'coffee_table', 'dining_table', 'desk', 'side_table', 'pendant', 'floor_lamp', 'other', 'other', 'decor', 'bench'])
        self.assertEqual(asked('要有沙發、茶几和吊燈'), ['sofa', 'coffee_table', 'pendant'])
        tray = item('圓角托盤', 'table', 32, 18, 3)
        self.assertEqual(function(tray), 'side_table')
        self.addCleanup(setattr, visual_library, '_notes', None)
        visual_library._notes = {tray['id']: dict(function='decor')}
        self.assertEqual(function(tray), 'decor')

    def test_every_piece_has_candidates_or_a_reason_and_notes_reach_the_index(self):
        for i, (name, kind, size) in enumerate([('橡木茶几', 'table', [110, 55, 38]), ('白色餐桌', 'table', [135, 90, 72]),
                                                ('布沙發', 'sofa', [200, 90, 80]), ('巨型地毯', 'rug', [900, 900, 1])]):
            self.items[i].update(name=name, type=kind, size=size)
        self.update()
        job = dict(prompt='北歐風客廳，要有茶几和立燈', catalog=self.items, areas=[[418, 294]], height=330, images=[], references=0)
        pieces, choices = retrieve(self.db, job, self.encoder)
        by = {p['piece']: p for p in pieces}
        self.assertEqual([p['piece'] for p in pieces][:2], ['coffee_table', 'floor_lamp'])     # what the request names comes first
        self.assertEqual((by['coffee_table']['refs'], by['coffee_table']['asked']), (['M1'], True))
        self.assertEqual(by['sofa']['refs'], ['M3'])
        self.assertEqual(by['floor_lamp']['reason'], 'the catalogue has no floor lamp')
        self.assertEqual(by['rug']['reason'], 'every rug is too large for this home, the smallest is 900 x 900 cm')
        self.assertTrue(all(p['refs'] or p['reason'] for p in pieces))
        self.assertEqual([c[1]['ref'] for c in choices], ['M1', 'M3'])
        self.assertEqual(len(board(choices, self.cache)['candidates']), 2)
        # A note changes what a model is for. Only that row of the index is rebuilt, and retrieval follows it.
        self.addCleanup(setattr, visual_library, '_notes', None)
        visual_library._notes = {'pack/1': dict(function='coffee_table')}
        result = self.update()
        self.assertEqual((result['updated'], result['reused']), (1, 3))
        self.assertEqual(sorted(retrieve(self.db, job, self.encoder)[0][0]['refs']), ['M1', 'M2'])
        self.assertEqual(self.update()['reused'], 4)

if __name__ == '__main__':
    unittest.main()
