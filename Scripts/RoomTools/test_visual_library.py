"""Offline integration using only synthetic thumbnails and an ephemeral database."""
import base64
import sqlite3
import tempfile
import unittest
from pathlib import Path

import cv2
import numpy as np

from visual_library import design_terms, finishes, Encoder, board, foreground, shortlist, sync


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


if __name__ == '__main__':
    unittest.main()
