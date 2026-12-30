"""Local-only CLIP retrieval. Model ids are stable; M numbers belong to one UE snapshot."""
import base64
import hashlib
import json
from pathlib import Path
import sqlite3

import cv2
import numpy as np

VERSION = 'clip-b32-6b7c523-foreground-v1'
NOTES = Path(__file__).with_name('asset_notes.json')
STYLES = ['Scandinavian', 'Japanese minimalist', 'industrial', 'classic', 'modern', 'rustic']
MATERIALS = ['light oak', 'dark wood', 'metal', 'fabric', 'leather', 'glass', 'plastic', 'stone']
SHAPES = ['rounded', 'angular', 'slender legs', 'boxy']
TYPES = {'sofa':'sofa', 'table':'coffee or dining table', 'chair':'chair', 'lamp':'lamp',
         'tvstand':'TV console', 'tv':'television screen', 'rug':'rug', 'shelf':'bookshelf',
         'cabinet':'cabinet', 'plant':'potted plant', 'bed':'bed', 'curtain':'curtain',
         'object':'home decoration', 'appliance':'kitchen appliance', 'other':'furniture'}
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
        self.tokenizer = tokenizer
        self.text = session('text')
        self.labels = normalized(self.text.run(None, {'input_ids':ids})[0])
        self.vision = session('vision')

    def text_vectors(self, prompts):
        self.tokenizer.enable_truncation(max_length=77)
        ids = np.array([v.ids for v in self.tokenizer.encode_batch(prompts)], dtype=np.int64)
        return normalized(self.text.run(None, {'input_ids':ids})[0])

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
    for category, hints in [('appliance',('冰箱','瓦斯爐','烤箱','微波爐')), ('tvstand',('電視櫃','tv-console','tv-stand')),
                            ('tv',('壁掛電視','薄型電視','wall-tv')), ('plant',('植栽','盆栽')),
                            ('curtain',('窗簾','curtain')), ('rug',('地毯',))]:
        if any(h in name for h in hints):
            return category
    group = item['type']
    if group == 'storage':
        return 'cabinet'
    return group if group in TYPES else 'other'


# What a piece of furniture is for. key: (label, words for CLIP, words that ask for it in a request)
PIECES = {
    'sofa': ('沙發', 'sofa', ('沙發',)),
    'armchair': ('單椅', 'armchair', ('單椅', '單人沙發', '休閒椅', '扶手椅')),
    'coffee_table': ('茶几', 'low coffee table', ('茶几', '咖啡桌')),
    'side_table': ('邊几', 'small side table', ('邊几', '邊桌', '床頭櫃')),
    'dining_table': ('餐桌', 'dining table', ('餐桌',)),
    'desk': ('書桌', 'desk', ('書桌', '辦公桌', '工作桌')),
    'dining_chair': ('餐椅', 'dining chair', ('餐椅', '椅子')),
    'bench': ('長凳', 'bench', ('長凳', '板凳', '穿鞋椅')),
    'tv': ('電視', 'television screen', ('電視',)),
    'tvstand': ('電視櫃', 'TV console', ('電視櫃',)),
    'rug': ('地毯', 'rug', ('地毯',)),
    'curtain': ('窗簾', 'curtain', ('窗簾', '紗簾')),
    'pendant': ('吊燈', 'pendant lamp', ('吊燈',)),
    'floor_lamp': ('立燈', 'floor lamp', ('立燈', '落地燈')),
    'table_lamp': ('桌燈', 'table lamp', ('桌燈', '檯燈')),
    'plant': ('植栽', 'potted plant', ('植栽', '盆栽', '植物')),
    'cabinet': ('收納櫃', 'storage cabinet', ('收納', '鞋櫃', '櫃子')),
    'wardrobe': ('衣櫃', 'wardrobe', ('衣櫃', '衣櫥')),
    'shelf': ('層架', 'bookshelf', ('層架', '書櫃', '書架')),
    'bed': ('床', 'bed', ('床',)),
    'counter': ('廚房下櫃', 'kitchen base cabinet with worktop', ('流理台', '下櫃', '檯面', '中島', '廚具')),
    'fridge': ('冰箱', 'refrigerator', ('冰箱',)),
    'cooktop': ('爐具', 'cooktop', ('瓦斯爐', '爐具', '爐台')),
    'hood': ('抽油煙機', 'range hood', ('抽油煙機',)),
    'wall_cabinet': ('吊櫃', 'kitchen wall cabinet', ('吊櫃',)),
    'appliance': ('小家電', 'small kitchen appliance', ('微波爐', '烤箱', '家電')),
    'decor': ('擺飾', 'home decoration', ('擺飾', '抱枕', '掛畫')),
}
# The pieces a room usually has, most important first.
ZONE_PIECES = {
    'living room': ['sofa', 'tvstand', 'tv', 'coffee_table', 'rug', 'curtain', 'pendant', 'armchair', 'floor_lamp', 'plant', 'decor'],
    'dining room': ['dining_table', 'dining_chair', 'pendant', 'bench', 'cabinet'],
    'entryway': ['cabinet', 'bench', 'rug', 'pendant'],
    'kitchen': ['counter', 'fridge', 'cooktop', 'hood', 'wall_cabinet', 'cabinet', 'appliance'],
    'bedroom': ['bed', 'side_table', 'wardrobe', 'curtain', 'table_lamp', 'rug', 'desk', 'cabinet', 'pendant'],
    'study': ['desk', 'dining_chair', 'shelf', 'cabinet', 'floor_lamp', 'table_lamp', 'rug', 'curtain', 'plant'],
    'bathroom': ['cabinet', 'shelf', 'plant'],
    'balcony': ['plant', 'armchair', 'side_table', 'bench'],
}
_notes = None


def notes():
    """Corrections for single models, by stable id. Class defaults cover the rest."""
    global _notes
    if _notes is None:
        try:
            _notes = json.loads(NOTES.read_text(encoding='utf-8'))
        except (OSError, ValueError):
            _notes = {}
    return _notes


def function(item):
    """What one catalogue model is for: a key of PIECES, or 'other'. From its note, else from category, name and size."""
    noted = notes().get(item['id'], {}).get('function')
    if noted in PIECES or noted == 'other':
        return noted
    k, name = kind(item), item['name'].lower()
    w, d, h = item['size']
    props = item.get('props') or {}
    if props.get('variant_of'):
        return 'other'                       # the same model with its door open or its blind raised
    for key, words in (('wardrobe', ('衣櫃', '衣櫥')), ('hood', ('抽油煙機',)), ('cooktop', ('瓦斯爐', '電磁爐', 'ih 爐')), ('fridge', ('冰箱',)), ('wall_cabinet', ('吊櫃',)),
                       ('counter', ('下櫃', '中島', '流理台'))):
        if any(t in name for t in words):
            return key
    if any(t in name for t in ('長凳', '板凳', '長椅', 'bench')):
        return 'bench'
    if k == 'sofa':
        return 'sofa' if w >= 120 else 'armchair'
    if k == 'table':
        if any(t in name for t in ('書桌', '辦公桌', '化妝桌', 'desk')):
            return 'desk'
        if any(t in name for t in ('茶几', '咖啡桌')) or (h <= 55 and max(w, d) >= 70):
            return 'coffee_table'
        return 'side_table' if h <= 62 or max(w, d) < 65 else 'dining_table'
    if k == 'chair':
        return 'armchair' if any(t in name for t in ('休閒椅', '單椅', '扶手椅', '躺椅')) else 'dining_chair'
    if k == 'lamp':
        if any(t in name for t in ('燈槽', '崁燈', '燈帶')):
            return 'other'       # built into the ceiling, not a piece to place
        if props.get('hanging') or 'ceiling_offset_m' in props or '吊燈' in name:
            return 'pendant'
        return 'floor_lamp' if h >= 110 else 'table_lamp'
    if k == 'object':
        small = props.get('rests_on_surfaces') or any(t in name for t in ('抱枕', '腰枕', '花器', '陶罐', '海報', '木框畫', '掛鐘', '擺飾'))
        return 'decor' if small else 'other'
    return k if k in PIECES else 'other'


def asked(prompt):
    """The pieces a request names."""
    text = prompt.lower()
    found = [key for key, (_, _, words) in PIECES.items() if any(w in text for w in words)]
    return found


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
    if not catalog:
        # No packs were loaded. That says nothing about the index, so keep it.
        return dict(counts,indexed=0)

    def commit_batch():
        vectors = model.encode([p[2] for p in pending])
        for (item, fingerprint, _, color), vector in zip(pending, vectors):
            similarities = model.labels @ vector
            start = 0
            tags = []
            for labels in (STYLES,MATERIALS,SHAPES):
                tags.append(labels[int(similarities[start:start+len(labels)].argmax())])
                start += len(labels)
            metadata = dict(color=color, tags=tags, name=item['name'], size=item['size'], kind=kind(item), function=function(item))
            db.execute('INSERT OR REPLACE INTO furniture VALUES (?,?,?,?)',
                       (item['id'],fingerprint,vector.astype('<f4').tobytes(),json.dumps(metadata)))
            counts['updated'] += 1
        pending.clear()

    for item in catalog:
        try:
            path = cache/Path(item['png']).name
            data = path.read_bytes()
            identity = [VERSION,item['png'],item['name'],item['size'],item['type'],item.get('version'),function(item)]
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


# The local English CLIP vocabulary needs style and room cues for Chinese requests.
CUES = {
    'Scandinavian': ('北歐','nordic'), 'Japanese minimalist': ('日系','日式','無印'),
    'minimalist': ('簡約','極簡'), 'industrial': ('工業',), 'modern': ('現代',),
    'classic': ('古典',), 'rustic': ('鄉村',), 'warm natural': ('溫暖','自然','暖色'),
    'light oak': ('橡木','淺木','原木'), 'walnut': ('胡桃',), 'cream white': ('奶油','米白','暖白'),
    'white': ('白色',), 'grey': ('灰',), 'black': ('黑色',), 'green': ('綠',),
    'fabric': ('布','亞麻'), 'leather': ('皮革',), 'marble': ('大理石',),
    'stone': ('石材',), 'metal': ('金屬',), 'glass': ('玻璃',), 'round': ('圓形','圓桌'),
}
ROOMS = {
    'living room': (('客廳','客餐廳','living'), ['sofa','tv','tvstand','table','rug','curtain','lamp','plant']),
    'dining room': (('餐廳','客餐廳','餐桌','dining'), ['table','chair','lamp']),
    'entryway': (('玄關','玄关','entryway','foyer'), ['cabinet','chair','lamp','rug']),
    'kitchen': (('廚房','kitchen'), ['cabinet','appliance','shelf']),
    'bedroom': (('臥室','臥房','主臥','次臥','bedroom'), ['bed','lamp','cabinet']),
    'study': (('書房','工作室','study'), ['table','chair','shelf','lamp']),
    'bathroom': (('浴室','衛浴','廁所','bathroom'), ['cabinet','shelf']),
    'balcony': (('陽台','balcony'), ['plant','chair']),
}


def design_terms(text):
    text = text.lower()
    cues = [name for name, terms in CUES.items() if name.lower() in text or any(t in text for t in terms)]
    rooms = [name for name,(terms,_) in ROOMS.items()
             if '全屋' in text or any(t in text for t in terms)]
    style = ' '.join(cues) or 'coordinated interior'
    return style,rooms


def finishes(job):
    # Both cooked Unreal textures and downloaded packs expose searchable material metadata.
    query = job.get('prompt','').lower()
    style,_ = design_terms(query)
    ranked = []
    for m in job.get('materials',[]):
        label = m['label'].lower()
        score = sum(4 for name,terms in CUES.items() if name in style and
                    (name.lower() in label or any(t in label for t in terms)))
        if 'Scandinavian' in style and any(t in label for t in ('淺橡','暖白','亞麻','米白','白色粉刷','light oak')):
            score += 3
        if any(term in query and term in label for term in ('淺橡木','灰橡木','深橡木','暖白','米白','奶油白','胡桃木')):
            score += 6
        if m['name'] and m['name'].lower() in query:
            score += 12
        if score:
            ranked.append((score,m['ref'],m['name']))
    return [[ref,name] for _,ref,name in sorted(ranked,key=lambda m:-m[0])[:16]]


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
    style,rooms = design_terms(job.get('prompt',''))
    wanted = list(dict.fromkeys(k for room in rooms for k in ROOMS[room][1]))
    prompts = ['a photo of '+style+' '+TYPES[k] for k in TYPES]
    text = model.text_vectors(prompts)
    views = np.vstack([model.encode(images[i:i+8]) for i in range(0,len(images),8)]) if images else text
    colors = lab([np.median(cv2.resize(im,(24,24)).reshape(-1,3),axis=0) for im in images]) if images else None
    similarities = views @ np.stack([r[2] for r in rows]).T
    evidence = views @ model.labels[-len(TYPES):].T
    evidence -= evidence.mean(axis=1,keepdims=True)
    styles = model.labels[:len(STYLES)] @ (views[::14] if images else text).mean(axis=0)
    scene_style = STYLES[styles.argmax()]
    used = set(job.get('previousModels',[]))
    groups = {}
    for i,(item,meta,_) in enumerate(rows):
        category = meta['kind'] = kind(item)
        w,d,h = item['size']
        if h>job['height'] or (job['areas'] and not any(
                (w<=a and d<=b) or (w<=b and d<=a) for a,b in job['areas'])):
            continue
        column = list(TYPES).index(category)
        semantic = float(similarities[column,i] if not images else text[column] @ rows[i][2])
        match = evidence[:,column]
        score = semantic
        if images:
            distance = np.linalg.norm(colors-lab([meta['color']])[0],axis=1)
            visual = similarities[:,i] + .55*match + .045*np.exp(-distance/48)
            score = float(visual.max() + .15*similarities[::14,i].mean() + .18*semantic)
        if category == 'table' and 'dining room' in rooms and 68 <= h <= 82:
            score += .025
        if meta['tags'][0]==scene_style:
            score += .012
        if item['ref'] in used:
            score -= .055
        groups.setdefault(category,[]).append((score,item,meta))
    for group in groups.values():
        group.sort(key=lambda r:-r[0])
    if rooms and 'bedroom' not in rooms and '床' not in job.get('prompt',''):
        groups.pop('bed',None)
    ordered = sorted(groups,key=lambda k:-groups[k][0][0])
    ordered = [k for k in wanted if k in groups] + [k for k in ordered if k not in wanted]
    choices = []
    for key in ordered[:max(10,len(wanted))]:
        group = groups[key]
        if key == 'table' and 'dining room' in rooms and 'living room' in rooms:
            # Keep both table functions in a combined space.
            low = next((r for r in group if r[1]['size'][2] <= 55),None)
            high = next((r for r in group if 68 <= r[1]['size'][2] <= 82),None)
            front = [row for row in (low,high) if row]
            group = front + [row for row in group if row not in front]
        choices.extend(group[:3])
    return choices

def retrieve(db, job, model, each=4):
    """For every piece the rooms of the request use, the models that are that piece, best match to the request first.

    Returns (pieces, choices): pieces is [{piece, label, asked, refs, reason}], choices the rows for the picture sheet.
    """
    catalog = {i['id']:i for i in job['catalog']}
    rows = [(catalog[k],json.loads(meta),np.frombuffer(blob,'<f4'))
            for k,meta,blob in db.execute('SELECT id,metadata,vector FROM furniture ORDER BY id') if k in catalog]
    style,rooms = design_terms(job.get('prompt',''))
    named = asked(job.get('prompt',''))
    wanted = list(dict.fromkeys(named+[k for room in rooms for k in ZONE_PIECES[room]]))
    if not rows or not wanted:
        return [],[]
    images = []
    for text in job['images'][:job['references']]:
        im = cv2.imdecode(np.frombuffer(base64.b64decode(text),np.uint8), cv2.IMREAD_COLOR)
        if im is not None:
            images.extend(regions(im))
    text = model.text_vectors(['a photo of '+style+' '+PIECES[k][1] for k in wanted])
    vectors = np.stack([r[2] for r in rows])
    semantic = text @ vectors.T
    visual = None
    if images:
        views = np.vstack([model.encode(images[i:i+8]) for i in range(0,len(images),8)])
        colors = lab([np.median(cv2.resize(im,(24,24)).reshape(-1,3),axis=0) for im in images])
        near = np.stack([np.exp(-np.linalg.norm(colors-lab([r[1]['color']])[0],axis=1)/48) for r in rows]).T
        # The closest region of any photo, backed by the look of the whole photos.
        visual = (views @ vectors.T + .045*near).max(axis=0) + .15*(views[::14] @ vectors.T).mean(axis=0)
    used = set(job.get('previousModels',[]))
    groups, large = {}, {}
    for i,(item,meta,_) in enumerate(rows):
        key = meta['function'] = function(item)
        meta['kind'] = kind(item)
        if key not in wanted:
            continue
        w,d,h = item['size']
        if h>job['height'] or (job['areas'] and not any((w<=a and d<=b) or (w<=b and d<=a) for a,b in job['areas'])):
            large.setdefault(key,[]).append(item)
            continue
        column = wanted.index(key)
        score = float(semantic[column,i]) if visual is None else float(visual[i] + .18*semantic[column,i])
        if item['ref'] in used:
            score -= .055
        groups.setdefault(key,[]).append((score,item,meta))
    pieces, choices = [], []
    for key in wanted:
        group = sorted(groups.get(key,[]),key=lambda r:-r[0])[:each]
        entry = dict(piece=key,label=PIECES[key][0],asked=key in named,refs=[r[1]['ref'] for r in group])
        if not group:
            small = min(large.get(key,[]),key=lambda m:m['size'][0]*m['size'][1],default=None)
            entry['reason'] = ('the catalogue has no '+PIECES[key][1]) if not small else \
                'every %s is too large for this home, the smallest is %d x %d cm' % (PIECES[key][1],small['size'][0],small['size'][1])
        pieces.append(entry)
        choices.extend(group)
    return pieces,choices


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
        if job.get('references') or job.get('prompt'):
            result['suggestedFinishes'] = finishes(job)
            if job.get('design'):
                # One list per piece, so each piece of the request has its own candidates or a stated gap.
                result['pieces'],choices = retrieve(db,job,model)
                result.update(board(choices,cache))
            else:
                result.update(board(shortlist(db,job,model),cache))
        return result
    finally:
        db.close()
