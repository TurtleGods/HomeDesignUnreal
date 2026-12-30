"""Local-only CLIP retrieval. Model ids are stable; M numbers belong to one UE snapshot."""
import base64
import hashlib
import json
from pathlib import Path
import sqlite3

import cv2
import numpy as np

VERSION = 'clip-b32-6b7c523-foreground-v1'
STYLES = ['Scandinavian', 'Japanese minimalist', 'industrial', 'classic', 'modern', 'rustic']
MATERIALS = ['light oak', 'dark wood', 'metal', 'fabric', 'leather', 'glass', 'plastic', 'stone']
SHAPES = ['rounded', 'angular', 'slender legs', 'boxy']
TYPES = {'sofa':'sofa', 'table':'coffee or dining table', 'chair':'chair', 'lamp':'lamp',
         'tvstand':'TV console', 'tv':'television screen', 'rug':'rug', 'shelf':'bookshelf',
         'cabinet':'cabinet', 'plant':'potted plant', 'bed':'bed', 'curtain':'curtain',
         'object':'home decoration', 'other':'furniture'}
LABELS = STYLES + MATERIALS + SHAPES + list(TYPES.values())


def normalized(x):
    return x / np.maximum(np.linalg.norm(x, axis=1, keepdims=True), 1e-8)


class Encoder:
    def __init__(self, folder):
        import onnxruntime as ort
        from tokenizers import Tokenizer
        opts = ort.SessionOptions()
        opts.intra_op_num_threads = 3
        opts.inter_op_num_threads = 1

        def session(name):
            return ort.InferenceSession(str(folder / (name+'_model_quantized.onnx')), opts,
                                        providers=['CPUExecutionProvider'])

        tokenizer = Tokenizer.from_file(str(folder/'tokenizer.json'))
        tokenizer.enable_padding(pad_id=49407, pad_token='<|endoftext|>')
        prompts = ['a photo of '+label+(' furniture' if i < len(LABELS)-len(TYPES) else '')
                   for i, label in enumerate(LABELS)]
        ids = np.array([item.ids for item in tokenizer.encode_batch(prompts)], dtype=np.int64)
        self.labels = normalized(session('text').run(None, {'input_ids':ids})[0])
        self.vision = session('vision')

    def encode(self, images):
        batch = []
        for image in images:
            h,w = image.shape[:2]
            ratio = 224/max(h,w)
            image = cv2.resize(image,(max(1,round(w*ratio)),max(1,round(h*ratio))), interpolation=cv2.INTER_AREA)
            h,w = image.shape[:2]
            canvas = np.full((224,224,3), 240, np.float32)
            canvas[(224-h)//2:(224-h)//2+h,(224-w)//2:(224-w)//2+w] = image[:,:,::-1]
            rgb = (canvas/255 - np.array([.48145466,.4578275,.40821073],np.float32))
            batch.append((rgb / np.array([.26862954,.26130258,.27577711],np.float32)).transpose(2,0,1))
        return normalized(self.vision.run(None, {'pixel_values': np.stack(batch)})[0])


def kind(item):
    name = (item['name']+' '+item['id']).lower()
    for category, hints in [('tvstand',('電視櫃','tv-console','tv-stand')),
                            ('tv',('壁掛電視','薄型電視','wall-tv')), ('plant',('植栽','盆栽')),
                            ('curtain',('窗簾','curtain')), ('rug',('地毯',))]:
        if any(h in name for h in hints):
            return category
    group = item['type']
    if group == 'storage':
        return 'cabinet'
    return group if group in TYPES else 'other'


def foreground(image):
    # Unreal thumbnails have a constant warm background. Keep white fabric and pale woods.
    mask = np.max(cv2.absdiff(image, np.broadcast_to(image[0,0],image.shape)), axis=2)>3
    if mask.sum()<40:
        raise ValueError('empty thumbnail')
    x,y,w,h = cv2.boundingRect(mask.astype('uint8'))
    color = np.median(image[mask],axis=0).astype('uint8')
    return image[y:y+h,x:x+w], color.tolist()


def sync(db, catalog, model, cache):
    db.execute('CREATE TABLE IF NOT EXISTS furniture(id TEXT PRIMARY KEY, fingerprint TEXT, vector BLOB, metadata TEXT)')
    saved = dict(db.execute('SELECT id,fingerprint FROM furniture'))
    pending, live = [], set()
    counts = dict(updated=0,reused=0,skipped=0,removed=0)

    def commit_batch():
        vectors = model.encode([p[2] for p in pending])
        for (item, fingerprint, _, color), vector in zip(pending, vectors):
            similarities = model.labels @ vector
            start = 0
            tags = []
            for labels in (STYLES,MATERIALS,SHAPES):
                tags.append(labels[int(similarities[start:start+len(labels)].argmax())])
                start += len(labels)
            metadata = dict(color=color, tags=tags, name=item['name'], size=item['size'], kind=kind(item))
            db.execute('INSERT OR REPLACE INTO furniture VALUES (?,?,?,?)',
                       (item['id'],fingerprint,vector.astype('<f4').tobytes(),json.dumps(metadata)))
            counts['updated'] += 1
        pending.clear()

    for item in catalog:
        try:
            path = cache/Path(item['png']).name
            data = path.read_bytes()
            identity = [VERSION,item['png'],item['name'],item['size'],item['type'],item.get('version')]
            fingerprint = hashlib.sha256(json.dumps(identity).encode()+data).hexdigest()
            if saved.get(item['id']) == fingerprint:
                counts['reused'] += 1
            else:
                image = cv2.imdecode(np.frombuffer(data,np.uint8),cv2.IMREAD_COLOR)
                if image is None:
                    raise ValueError('thumbnail decode failed')
                crop,color = foreground(image)
                pending.append((item,fingerprint,crop,color))
            live.add(item['id'])
        except (OSError,cv2.error,ValueError):
            counts['skipped'] += 1
        if len(pending)==8:
            commit_batch()
    if pending:
        commit_batch()
    stale = saved.keys()-live
    db.executemany('DELETE FROM furniture WHERE id=?',[(key,) for key in stale])
    counts.update(removed=len(stale),indexed=len(live))
    return counts


def regions(image):
    # Overlapping windows, not object masks. Match small details as well as whole-room context.
    h,w = image.shape[:2]
    yield image
    for fraction, n in ((.62,2),(.38,3)):
        a,b = max(1,round(w*fraction)),max(1,round(h*fraction))
        for x in np.linspace(0,w-a,n,dtype=int):
            for y in np.linspace(0,h-b,n,dtype=int):
                yield image[y:y+b,x:x+a]


def lab(colors):
    return cv2.cvtColor(np.array(colors,np.uint8)[None,:,:],cv2.COLOR_BGR2LAB)[0].astype(float)


def shortlist(db, job, model):
    catalog = {i['id']:i for i in job['catalog']}
    rows = [(catalog[k],json.loads(meta),np.frombuffer(blob,'<f4'))
            for k,meta,blob in db.execute('SELECT id,metadata,vector FROM furniture ORDER BY id') if k in catalog]
    if not rows:
        return []
    images = []
    for text in job['images'][:job['references']]:
        im = cv2.imdecode(np.frombuffer(base64.b64decode(text),np.uint8), cv2.IMREAD_COLOR)
        if im is not None:
            images.extend(regions(im))
    if not images:
        return []
    views = np.vstack([model.encode(images[i:i+8]) for i in range(0,len(images),8)])
    colors = lab([np.median(cv2.resize(im,(24,24)).reshape(-1,3),axis=0) for im in images])
    similarities = views @ np.stack([r[2] for r in rows]).T
    evidence = views @ model.labels[-len(TYPES):].T
    evidence -= evidence.mean(axis=1,keepdims=True)
    styles = model.labels[:len(STYLES)] @ views[::14].mean(axis=0)
    scene_style = STYLES[styles.argmax()]
    used = set(job.get('previousModels',[]))
    groups = {}
    for i,(item,meta,_) in enumerate(rows):
        category = meta['kind']
        w,d,h = item['size']
        if h>job['height'] or (job['areas'] and not any(
                (w<=a and d<=b) or (w<=b and d<=a) for a,b in job['areas'])):
            continue
        match = evidence[:,list(TYPES).index(category)]
        distance = np.linalg.norm(colors-lab([meta['color']])[0],axis=1)
        visual = similarities[:,i] + .55*match + .045*np.exp(-distance/48)
        score = float(visual.max() + .15*similarities[::14,i].mean())
        if meta['tags'][0]==scene_style:
            score += .012
        if item['ref'] in used:
            score -= .055
        groups.setdefault(category,[]).append((score,item,meta))
    for group in groups.values():
        group.sort(key=lambda r:-r[0])
    ordered = sorted(groups,key=lambda k:-groups[k][0][0])
    choices = []
    for key in ordered[:10]:
        choices.extend(groups[key][:3])
    return choices

def board(choices,cache):
    if not choices:
        return {}
    canvas = np.full((((len(choices)+4)//5)*198, 5*202,3),245,np.uint8)
    summary = []
    for i,(_,item,meta) in enumerate(choices):
        image = cv2.imdecode(np.frombuffer((cache/Path(item['png']).name).read_bytes(),np.uint8),cv2.IMREAD_COLOR)
        x,y = (i%5)*202, (i//5)*198
        canvas[y:y+156,x+23:x+179] = cv2.resize(image,(156,156),interpolation=cv2.INTER_AREA)
        size = 'x'.join(str(round(v)) for v in item['size'])
        cv2.putText(canvas,item['ref'],(x+6,y+182),cv2.FONT_HERSHEY_SIMPLEX,.55,(20,20,20),2,cv2.LINE_AA)
        cv2.putText(canvas,size,(x+68,y+181),cv2.FONT_HERSHEY_SIMPLEX,.39,(55,55,55),1,cv2.LINE_AA)
        summary.append([item['ref'],meta['kind'],*meta['tags'],'#%02x%02x%02x'%tuple(meta['color'][::-1])])
    return dict(board=base64.b64encode(cv2.imencode('.jpg',canvas,[cv2.IMWRITE_JPEG_QUALITY,88])[1]).decode(),
                candidates=summary)


def library(job, root):
    cache = root/'CatalogThumbs'/'v1'
    model = Encoder(root/'RoomTools'/'clip-b32')
    db = sqlite3.connect(root/'RoomTools'/'visual-library.sqlite',timeout=30)
    try:
        with db:
            counts = sync(db,job['catalog'],model,cache)
        result = dict(stats=counts)
        if job.get('references'):
            result.update(board(shortlist(db,job,model),cache))
        return result
    finally:
        db.close()
