"""Print what a live run did. Usage: show.py <run folder> [original scene json]"""
import glob
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from draw_plan import draw

sys.stdout.reconfigure(encoding='utf-8')
run = Path(sys.argv[1])
original = json.load(open(sys.argv[2], encoding='utf-8-sig')) if len(sys.argv) > 2 else None
r = json.load(open(run/'result.json', encoding='utf-8'))
print({k: r.get(k) for k in ('old', 'zones', 'zonesDone', 'requests', 'inputTokens', 'outputTokens', 'costUsd', 'spentUsd', 'seconds', 'chosen')})
print(r.get('brief', ''))
print('\n'.join(r.get('record', [])))
for f in sorted(glob.glob(str(run/'reply-*.json')), key=lambda f: int(f.split('-')[-1][:-5])):
    d = json.load(open(f, encoding='utf-8'))
    args = d.get('args') or {}
    print(Path(f).name, d.get('tool'), d.get('local', ''), {k: v for k, v in args.items() if isinstance(v, int)})
    for p in args.get('pieces', []):
        print('   ', json.dumps(p, ensure_ascii=False))
    for key in ('style', 'palette', 'zones', 'finishes', 'missing', 'note', 'summary', 'refs'):
        if args.get(key):
            print('   ', key, json.dumps(args[key], ensure_ascii=False)[:600])
    if 'actions' in args:
        print('    actions', len(args['actions']))
for n, v in enumerate(r['versions'], 1):
    print(f"VERSION {n} hard={v['hard']} warnings={v['warnings']} visual={v['visual']} applied={v['applied']}/{v['actions']}")
    print(v['report'][:3000])
    print(v['problems'])
    scene = run/f'v{n}-scene.json'
    if scene.exists():
        added = draw(json.load(open(scene, encoding='utf-8')), str(run/f'v{n}-top.png'), original)
        print('\n'.join(added))
print('ANSWER', '\n'.join(r['answer'])[:1500])
