"""Offline integration using only synthetic thumbnails and an ephemeral database."""
import base64
import sqlite3
import tempfile
import unittest
from pathlib import Path

import cv2
import numpy as np

from visual_library import Encoder, board, foreground, shortlist, sync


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

    def test_foreground(self):
        image = cv2.imdecode(np.frombuffer(png((120,80,40)),np.uint8),1)
        crop,color = foreground(image)
        self.assertEqual(crop.shape[:2],(127,197))
        self.assertEqual(color,[120,80,40])


if __name__ == '__main__':
    unittest.main()
