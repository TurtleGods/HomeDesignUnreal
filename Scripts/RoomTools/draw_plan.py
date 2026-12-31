"""Draw a saved scene from above, to judge a layout without opening the app. Usage: draw_plan.py scene.json out.png [original.json]"""
import json
import math
import sys

import cv2
import numpy as np

from placement import rect

FILL = dict(floorzone=(238, 232, 224), wall=(90, 90, 90), windowwall=(210, 170, 90), doorway=(120, 200, 240), slidingdoor=(120, 200, 240), column=(60, 60, 60))


def draw(scene, out, original=None):
    items = scene['Items']
    old = {i.get('Id') for i in (original or {}).get('Items', [])}
    boxes = [rect(i) for i in items]
    x0, z0 = min(b[0] for b in boxes)-40, min(b[1] for b in boxes)-40
    x1, z1 = max(b[2] for b in boxes)+40, max(b[3] for b in boxes)+40
    s = min(1600/(x1-x0), 1600/(z1-z0))
    im = np.full((int((z1-z0)*s), int((x1-x0)*s), 3), 255, np.uint8)

    def pt(x, z):
        return int((x-x0)*s), int((z-z0)*s)

    order = sorted(range(len(items)), key=lambda n: (items[n]['Kind'] != 'floorzone', items[n].get('Y', 0)))
    for n in order:
        i, b = items[n], boxes[n]
        if i['Kind'] in ('beam', 'ceilingpanel', 'light', 'lightstrip'):
            continue
        new = original is not None and i.get('Id') not in old
        colour = FILL.get(i['Kind'], (150, 190, 150) if new else (200, 200, 200))
        cv2.rectangle(im, pt(b[0], b[1]), pt(b[2], b[3]), colour, -1 if i['Kind'] in FILL or i.get('Y', 0) < 1.8 else 2)
        cv2.rectangle(im, pt(b[0], b[1]), pt(b[2], b[3]), (40, 40, 40), 1)
        if i['Kind'] not in FILL:
            a = i.get('Rotation', 0)
            cx, cz = i['X']*100, i['Z']*100
            cv2.arrowedLine(im, pt(cx, cz), pt(cx+math.sin(a)*30, cz+math.cos(a)*30), (0, 0, 200), 2, tipLength=.4)
            cv2.putText(im, f'I{n+1}', pt(b[0]+3, b[1]+14), cv2.FONT_HERSHEY_SIMPLEX, .45, (0, 0, 0), 1, cv2.LINE_AA)
    cv2.imwrite(out, im)
    return [f"I{n+1} {i.get('Name', '')} {rect(i)}" for n, i in enumerate(items) if original is not None and i.get('Id') not in old]


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    scene = json.load(open(sys.argv[1], encoding='utf-8-sig'))
    original = json.load(open(sys.argv[3], encoding='utf-8-sig')) if len(sys.argv) > 3 else None
    print('\n'.join(draw(scene, sys.argv[2], original)))
