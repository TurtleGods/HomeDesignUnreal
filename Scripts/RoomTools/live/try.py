"""Solve one zone offline from a recorded reply. Usage: try.py <trace folder> <reply number> [scene file] [json overriding pieces]."""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import zone_design

sys.stdout.reconfigure(encoding='utf-8')
folder, n = Path(sys.argv[1]), sys.argv[2]
request = json.loads((folder/f'request-{n}.json').read_text(encoding='utf-8'))
text = request['input'] if isinstance(request['input'], str) else request['input'][0]['content'][0]['text']
key = re.search(r'ZONE (\S+)', text).group(1)
import packs
known = {m['name']: m for m in packs.catalog()}     # the request lists names and sizes only: the rest comes from the packs
catalog = []
for ref, name, w, d, h in re.findall(r'^  (M\d+) (.+?), (\d+) x (\d+) x (\d+)', text, re.M):
    row = known.get(name, {})
    catalog.append(dict(ref=ref, id=row.get('id', ref), name=name, type=row.get('type', ''), size=[float(w), float(d), float(h)],
                        props=row.get('props', {}), png=''))
more = sys.argv[3:]
plan = Path(more.pop(0)) if more and not more[0].startswith('[') else Path(__file__).resolve().parents[3]/'Content/Homeform/Data/B9.homeform.json'
scene = json.loads(plan.read_text(encoding='utf-8-sig'))
job = dict(scene=scene, prompt=text[text.rfind('REQUEST')+8:].strip() or '設計客廳、餐廳、玄關及廚房', catalog=catalog, materials=[], height=330)
zone = next(z for z in zone_design.context(job) if z['key'] == key)
ask = json.loads((folder/f'reply-{n}.json').read_text(encoding='utf-8'))['args']
if more:
    ask['pieces'] = json.loads(more[0])
out = zone_design.compile_zone(dict(job, compile=dict(ask, floors=zone['floors'], finishes=[])))
print(out['report'])
