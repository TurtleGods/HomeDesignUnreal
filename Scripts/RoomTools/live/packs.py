"""The installed packs as the catalogue rows the app sends, for checks that run without the app.

M numbers here are not the app's: they belong to one run. Usage: packs.py [request text] [scene file] prints each zone as the model sees it.
"""
import json
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))


def version(folder):
    return tuple(int(p) if p.isdigit() else 0 for p in folder.name.split('.'))


def catalog(root=ROOT/'Saved'/'model-packs'):
    rows = []
    for pack in sorted(p for p in root.iterdir() if p.is_dir() and not p.name.startswith('.')):
        latest = max((v for v in pack.iterdir() if (v/'catalog.json').exists()), key=version, default=None)
        if not latest:
            continue
        for m in json.loads((latest/'catalog.json').read_text(encoding='utf-8-sig')).get('models', []):
            w, h, d = (v*100 for v in m['dimensions_m'])
            props = m.get('properties') or {}
            rows.append(dict(ref=f'M{len(rows)+1}', id=f"{pack.name}/{m['id']}", name=m['name'], type=props.get('type', ''),
                             size=[w, d, h], props=props, png=''))
    return rows


if __name__ == '__main__':
    import visual_library
    import zone_design
    sys.stdout.reconfigure(encoding='utf-8')
    prompt = sys.argv[1] if len(sys.argv) > 1 else '北歐風客廳，要有沙發、電視櫃、茶几'
    scene = json.loads(Path(sys.argv[2] if len(sys.argv) > 2 else ROOT/'Content/Homeform/Data/B9.homeform.json').read_text(encoding='utf-8-sig'))
    job = dict(scene=scene, prompt=prompt, catalog=catalog(), materials=[], height=330, areas=[], images=[], references=0, design=True)
    db = sqlite3.connect(ROOT/'Saved/RoomTools/visual-library.sqlite')
    job['pieces'], choices = visual_library.retrieve(db, job, visual_library.Encoder(ROOT/'Saved/RoomTools/clip-b32'))
    job['candidates'] = [[i['ref'], m['kind'], *m['tags'], '#%02x%02x%02x' % tuple(m['color'][::-1])] for _, i, m in choices]
    for zone in zone_design.context(job):
        print(zone['text'])
