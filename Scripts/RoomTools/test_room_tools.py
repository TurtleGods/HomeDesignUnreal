import base64
import unittest

import cv2
import numpy as np

from room_tools import solve, measure


def chair(index, x, z):
    return dict(index=index, box=[x,z,50,50], room=[-200,-150,200,150])


class RoomTests(unittest.TestCase):
    def test_colour_order(self):
        frame = np.full((96,160,3), (30,120,230), np.uint8)
        data = cv2.imencode('.png',frame)[1]
        self.assertEqual(measure(base64.b64encode(data))['palette'][0].split()[0],'#e6781e')

    def test_stable(self):
        self.assertEqual(solve(dict(pieces=[chair(1,0,0)], fixed=[]))['moves'],[])

    def test_small_accent(self):
        frame = np.full((100,160,3), 175, np.uint8)
        frame[10:20,10:20] = (98,85,30)
        data = cv2.imencode('.png',frame)[1]
        self.assertIn('#1e5562', measure(base64.b64encode(data))['small_accents'])

    def test_edge_and_door(self):
        result = solve(dict(pieces=[chair(3,190,0)], fixed=[[135,-60,150,60]]))
        self.assertEqual(result['moves'],[dict(index=3,x=175,z=0)])

    def test_door_retry(self):
        job = dict(pieces=[dict(index=1,box=[-205,170,280,40],room=[-365,150,53,444.5])],
                   fixed=[[-460,185,-285,402]])
        result = solve(job)
        self.assertEqual(result['moves'],[dict(index=1,x=-145,z=170)])

    def test_pair(self):
        result = solve(dict(pieces=[chair(1,0,0),chair(4,0,0)],fixed=[]))
        centres = {m['index']:(m['x'],m['z']) for m in result['moves']}
        self.assertEqual(result['status'],'ok')
        delta = [abs(a-b) for a,b in zip(centres.get(1,(0,0)),centres.get(4,(0,0)))]
        self.assertEqual(max(delta),50)

    def test_infeasible_does_not_relocate(self):
        self.assertEqual(solve(dict(pieces=[chair(0,0,0)],fixed=[[-60,-60,60,60]])),dict(status='blocked'))


if __name__ == '__main__':
    unittest.main()
