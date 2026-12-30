"""Read-only scene analysis. Never return a project, file paths or executable commands."""
import base64
import json
import math
import struct
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
CASES = ROOT / 'Content/Homeform/Data/DesignCases'
AREAS = {
    'living': (('客廳','客餐廳','客厅','living'), '沙發面向電視本體，另配電視櫃，茶几與座位留活動空間，窗簾避開門。'),
    'dining': (('餐廳','餐厅','餐桌','dining','過渡帶'), '核對用餐人數，長凳靠牆，保留椅子拉出空間。吊燈對準桌面，避開行走區。'),
    'entry': (('玄關','玄关','entryway','foyer'), '鞋櫃及換鞋凳避開入口與門扇，核對柱邊淨寬，安排照明與置物。'),
    'kitchen': (('廚房','厨房','kitchen'), '依實際櫃體檢查水槽、爐具、冰箱、備餐區和抽油煙機。水槽上不可放電器，保留陽台入口。'),
}
NEEDS = {'living':['sofa','tv'], 'dining':['table','seat'], 'entry':['storage'], 'kitchen':['sink','cooktop','fridge']}
TERMS = {'tv':('電視','电视','television',' tv'), 'pendant':('吊燈','吊灯','pendant'), 'sofa':('沙發','沙发','sofa'),
         'fridge':('冰箱','fridge'), 'table':('餐桌','dining table'), 'storage':('鞋櫃','鞋柜'), 'sink':('水槽',),
         'cooktop':('瓦斯爐','爐具','cooktop'), 'rug':('地毯','rug'), 'curtain':('窗簾','curtain')}
LABEL = dict(tv='電視',sofa='沙發',table='餐桌',seat='餐椅或長凳',storage='玄關收納',sink='水槽',
             cooktop='爐具',fridge='冰箱',pendant='吊燈',rug='地毯',curtain='窗簾')
ZH = dict(living='客廳', dining='餐廳', entry='玄關', kitchen='廚房')


def has(text, words):
    return any(w in text.lower() for w in words)


def requested(text):
    import re
    positive = re.sub(r'(?:不需要|不用|不要|不含|不設計|不動|保留原有|維持原樣|except |without |no )[^，。；、,\n]{0,18}', '', text.lower())
    rooms = [k for k,(aliases,_) in AREAS.items() if has(positive, aliases) or '全屋' in positive]
    return rooms, {k for k,t in TERMS.items() if has(positive,t)}


def box(i):
    angle = i.get('Rotation',0)
    c,s = abs(math.cos(angle)),abs(math.sin(angle))
    w,d = i['Width']*50,i['Depth']*50
    x,z = i.get('X',0)*100,i.get('Z',0)*100
    return [round(v,1) for v in (x-c*w-s*d,z-s*w-c*d,x+c*w+s*d,z+s*w+c*d)]


def inside(i,b):
    return b[0] <= i['X']*100 <= b[2] and b[1] <= i['Z']*100 <= b[3]


def zones(items,rooms):
    floors = [(n,i) for n,i in enumerate(items,1) if i['Kind']=='floorzone']
    result = {}
    for room in rooms:
        options = [(n,i) for n,i in floors if has(i.get('PlanLabel','')+' '+i.get('Name',''),AREAS[room][0])]
        if room=='living':
            ordinary = [(n,i) for n,i in options if '過渡帶' not in i.get('Name','')]
            options = ordinary or options
        if room=='dining':
            dedicated = [(n,i) for n,i in options if '客餐' not in i.get('Name','')]
            options = dedicated or options
        result[room] = [{'floor':f'I{n}','bounds':box(i)} for n,i in options]
    return result


def sheet(entries):
    tiles = []
    for label,path in entries:
        try:
            if not path.is_file() or path.stat().st_size > 24000000:
                continue
            im = cv2.imdecode(np.frombuffer(path.read_bytes(),np.uint8),cv2.IMREAD_REDUCED_COLOR_2)
            if im is None:
                continue
            h,w = im.shape[:2]
            scale = min(252/w,154/h)
            im = cv2.resize(im,(max(1,round(w*scale)),max(1,round(h*scale))),interpolation=cv2.INTER_AREA)
            tile = np.full((180,256,3),245,np.uint8)
            y,x = (154-im.shape[0])//2,(256-im.shape[1])//2
            tile[y:y+im.shape[0],x:x+im.shape[1]] = im
            cv2.putText(tile,label,(8,173),cv2.FONT_HERSHEY_SIMPLEX,.5,(25,25,25),1,cv2.LINE_AA)
            tiles.append(tile)
        except (OSError,cv2.error):
            continue
    if not tiles:
        return ''
    cols = min(4,len(tiles))
    while len(tiles)%cols:
        tiles.append(np.full_like(tiles[0],245))
    canvas = np.vstack([np.hstack(tiles[j:j+cols]) for j in range(0,len(tiles),cols)])
    return base64.b64encode(cv2.imencode('.jpg',canvas,[cv2.IMWRITE_JPEG_QUALITY,86])[1]).decode()


def case_catalog(catalog):
    models = {m['id']:m for m in catalog}
    # These assets moved packs after the B09 example was authored.
    for name in ('reference-wall-tv-65','espresso-machine-steel-23','silver-side-by-side-fridge-912','kettle-white-23'):
        current = models.get('homeform-appliances/'+name)
        if current:
            models.setdefault('homeform-lounge/'+name,current)
    return models


def example(job,rooms):
    prompt = job['prompt']
    matches = []
    for path in sorted(CASES.glob('*/case.json')):
        data = json.loads(path.read_text(encoding='utf-8'))
        if not has(prompt,data['tags']) or not rooms:
            continue
        common = set(rooms).intersection(data['zones'])
        if common:
            matches.append((len(common),path.parent,data))
    if not matches:
        return {},[]
    _,folder,data = max(matches,key=lambda m:m[0])
    ids = {key:m['ref'] for key,m in case_catalog(job['catalog']).items()}
    surfaces = {m['key']:m['ref'] for m in job['materials']}
    hints = {}
    for k in rooms:
        if k not in data['zones']:
            continue
        floor = data['result'][data['zones'][k][0]]
        bounds = box(floor)
        rows = []
        for i in data['result']:
            if i.get('ModelId') not in ids or not inside(i,bounds):
                continue
            rows.append([ids[i['ModelId']],round(i['X']*100-bounds[0],1),round(i['Z']*100-bounds[1],1),
                         round(i['Y']*100,1),round(math.degrees(i['Rotation'])),round(i['Height']*100,1)])
        hints[k] = dict(lesson=data['lessons'][k],size=[bounds[2]-bounds[0],bounds[3]-bounds[1]],
                        finish=surfaces.get(floor['Surface']['Material']),examples=rows)
    photos = [(f'case {j}',folder/Path(name).name) for j,name in enumerate(data['photos'],1)]
    return dict(title=data['title'],format='M, X/Z offset from floor min in cm, Y cm, rotation deg, height cm. Adapt to current geometry, never copy blindly.',zones=hints),photos


def parts(path):
    # GLB JSON header only. Bounds are per primitive in mesh-local axes, not world positions.
    with path.open('rb') as stream:
        magic,version,total,size,kind = struct.unpack('<4sIIII',stream.read(20))
        if magic!=b'glTF' or version!=2 or kind!=0x4e4f534a or size>min(8000000,total-20):
            return []
        gltf = json.loads(stream.read(size))
    rows = []
    for mesh in gltf['meshes']:
        for p in mesh['primitives']:
            a = gltf['accessors'][p['attributes']['POSITION']]
            if 'min' not in a or 'max' not in a:
                continue
            name = gltf['materials'][p['material']].get('name','') if 'material' in p else ''
            rows.append([mesh.get('name','')[:36],name[:48]]+[round(v*100,2) for v in a['min']+a['max']])
            if len(rows)>=18:
                return rows
    return rows


def inspect(job):
    refs = set(job['inspect'][:12])
    tiles,details = [],{}
    for m in job['catalog']:
        if m['ref'] not in refs:
            continue
        tiles.append((m['ref'],ROOT/'Saved/CatalogThumbs/v1'/Path(m['png']).name))
        try:
            rows = parts(Path(m['glb']))
        except (OSError,ValueError,KeyError,IndexError,TypeError,struct.error):
            rows = []
        details[m['ref']] = [m['name'],m['size'],rows]
    for m in job['materials']:
        if m['ref'] in refs:
            details[m['ref']] = m['label']
            tiles.append((m['ref'],Path(m.get('texture',''))))
    for n,item in enumerate(job['scene']['Items'],1):
        if f'I{n}' in refs and item['Kind']=='floorzone':
            b = box(item)
            details[f'I{n}'] = dict(bounds=b,contents=[f'I{j}' for j,i in enumerate(job['scene']['Items'],1) if inside(i,b)][:50])
    return dict(details=details,format='model: name, size WDH cm, mesh-local GLB primitive bounds [mesh, material, min XYZ, max XYZ] cm before node transforms',board=sheet(tiles))


def brief(job,result):
    rooms,_ = requested(job['prompt'])
    seed = case_seed(job)
    if seed:
        result['seed'] = seed
    case,photos = example(job,rooms)
    refs = {row[0] for row in result.get('suggestedFinishes',[])[:8]}
    textures = [(m['ref'],Path(m.get('texture',''))) for m in job['materials'] if m['ref'] in refs]
    result.update(zones=zones(job['scene']['Items'],rooms),rules={k:AREAS[k][1] for k in rooms},
                  case=case,styleBoard=sheet(photos+textures))

def roles(i):
    name = i.get('Name','')+' '+i.get('ModelId','')
    kind = (i.get('Properties') or {}).get('type',i['Kind'])
    keys = {k for k,t in TERMS.items() if has(name,t)}
    if kind in ('sofa','sink','fridge','cooktop','rug','curtain','tv'):
        keys.add(kind)
    if '電視櫃' in name or 'tv-console' in name:
        keys.discard('tv')
    if kind=='table' and .65<=i['Height']<=.85:
        keys.add('table')
    if kind=='chair' or has(name,['長凳','板凳']):
        keys.add('seat')
        keys.discard('sofa')
    if kind in ('storage','cabinet') and i['Depth']>.2:
        keys.add('storage')
    return keys


def audit(job):
    items = job['scene']['Items']
    rooms,explicit = requested(job['prompt'])
    areas = zones(items,rooms)
    blockers,advice = [],[]
    furnishings = [i for i in items if i['Kind'] not in ('floorzone','wall','doorway','windowwall','slidingdoor','column','beam','ceilingpanel')]
    kinds = [(i,roles(i)) for i in furnishings]
    found = set().union(*(k for _,k in kinds))
    for k in sorted(explicit-found):
        blockers.append('缺少'+LABEL[k])
    full = has(job['prompt'],['佈置','布置','設計','设计','規劃','裝潢','design','furnish','全屋'])
    coverage = {}
    for room in rooms:
        floors = areas[room]
        group = [(i,k) for i,k in kinds if not floors or any(inside(i,f['bounds']) for f in floors)]
        present = set().union(*(k for _,k in group))
        coverage[room] = sorted(present)
        if not floors:
            advice.append(ZH[room]+'沒有獨立區域標記，需目視確認')
        if full:
            for key in NEEDS[room]:
                if key not in present and not has(job['prompt'],['不要'+LABEL[key],'不用'+LABEL[key],'不需要'+LABEL[key]]):
                    blockers.append(ZH[room]+'未找到'+LABEL[key])
        if room=='living' and full:
            for sofa,keys in group:
                if 'sofa' not in keys:
                    continue
                x,z,u,v = box(sofa)
                for table,_ in group:
                    if not has(table['Name'],['茶几','coffee table']):
                        continue
                    a,b,c,d = box(table)
                    gap = math.hypot(max(0,x-c,a-u),max(0,z-d,b-v))
                    if gap < 30:
                        advice.append(f'沙發與茶几平面間距約 {gap:.0f} cm，建議留 35–45 cm')
        if room=='dining':
            tables = [i for i,k in group if 'table' in k]
            lamps = [i for i,k in group if 'pendant' in k]
            if tables and lamps and min(math.hypot(t['X']-l['X'],t['Z']-l['Z']) for t in tables for l in lamps)>.35:
                advice.append('餐桌與吊燈中心相距超過 35 cm')
            # Count seating by table proximity across adjoining open-plan floor boundaries.
            def at_table(i, table):
                x,z,u,v = box(table)
                return x-65 <= i['X']*100 <= u+65 and z-65 <= i['Z']*100 <= v+65
            seats = sum(2 if has(i['Name'],['板凳','長凳']) else 1 for i,k in kinds
                        if 'seat' in k and any(at_table(i,t) for t in tables))
            if has(job['prompt'],['四人','4人','四位']) and seats<4:
                blockers.append('餐區不足四個座位')
    old = {i['Id']:i for i in job['original']['Items']}
    for i,k in kinds:
        if old.get(i['Id'])==i or i.get('Y',0)>.8 or i['Height']<.08 or 'curtain' in k:
            continue
        x,z,u,v = box(i)
        for door in items:
            if door['Kind'] not in ('doorway','slidingdoor'):
                continue
            a,b,c,d = box(door)
            dx,dz = (0,75) if c-a>d-b else (75,0)
            if min(c+dx,u)-max(a-dx,x)>2 and min(d+dz,v)-max(b-dz,z)>2:
                message = i['Name']+'侵入'+door['Name']+'前方 75 cm'
                # A wide sliding panel may still have a usable opening at the other end.
                if door['Kind']=='slidingdoor' and (max(x-a,c-u) if c-a>d-b else max(z-b,d-v))>=90:
                    advice.append(message+'，請核對可開啟側')
                else:
                    blockers.append(message)
    return dict(coverage=coverage,blockers=list(dict.fromkeys(blockers))[:20],advice=advice)


def case_seed(job):
    """Only pre-stage the unchanged four-zone B09 template. Never write the open document."""
    prompt = job['prompt']
    rooms,_ = requested(prompt)
    if (set(rooms)!=set(AREAS) or not has(prompt,['北歐','北欧','nordic','scandinavian'])
            or not has(prompt,['設計','佈置','布置','design','furnish']) or job.get('references') or job.get('followup')
            or has(prompt,['不要','不用','不含','保留','不動','不改','不需要','維持','只','全屋','without','keep','except','only','no '])):
        return None
    path = CASES/'B09-NordicDaylight/case.json'
    if not path.is_file():
        return None
    case = json.loads(path.read_text(encoding='utf-8'))
    scene = job['scene']
    items = scene['Items']
    if len(items)!=len(case['original']) or abs(scene.get('Room',{}).get('Height',0)-3.3)>.001:
        return None
    for item,base in zip(items,case['original']):
        if item.get('Locked') or item.get('ModelId') or (item.get('Surface') or {}).get('Material'):
            return None
        if any(item.get(k)!=base.get(k) for k in ('Kind','Name','Color')):
            return None
        if any(abs(item.get(k,0)-base.get(k,0))>.001 for k in ('X','Y','Z','Width','Height','Depth','Rotation')):
            return None
    meta = case['template']
    models = case_catalog(job['catalog'])
    mats = {m['key']:m['ref'] for m in job['materials']}
    actions = []

    def add(op,target,source,fields):
        changes = [dict(field=k,value=str(v)) for k,v in fields.items()]
        actions.append(dict(op=op,target=target,source=source,changes=changes))

    for n in (9,10,11,12):
        surface = case['result'][n]['Surface']
        if surface['Material'] in mats:
            add('edit',f'I{n+1}','',{'Surface.Material':mats[surface['Material']],
                                    'Surface.Width':surface['Width']*100,'Surface.Height':surface['Height']*100})
    add('edit','room','',{'MasterLights':'true'})
    add('remove','I'+str(meta['replaceCounter']),'',{})
    for n,item in enumerate(case['result'][meta['modelsStart']:],1):
        if n in meta['recessedOrInset']:
            continue  # Inset pieces need a cavity test; rectangular collision checks cannot certify them.
        if item['Kind']=='cabinet' and not item.get('ModelId'):
            # Built-in cabinets only accept paint. Keep the case's sage fallback.
            fields = dict(Name='廚房｜鼠尾草綠防濺板',Color=item['Color'],Rotation=round(math.degrees(item['Rotation']),2))
            fields.update({k:round(item[k]*100,3) for k in ('X','Y','Z','Width','Depth','Height')})
            add('add','N'+str(n),'cabinet',fields)
            continue
        model = models.get(item.get('ModelId'))
        if not model or len(model.get('size',[]))!=3 or ('glb' in model and not Path(model['glb']).is_file()):
            return None
        fields = {k:round(item[k]*100,3) for k in ('X','Z')}
        fields['Rotation'] = round(math.degrees(item['Rotation']),2)
        for key,size in zip(('Width','Depth','Height'),model['size']):
            if abs(size-item[key]*100)>.05:
                fields[key]=round(item[key]*100,3)
        # Fit the plant beside the door and leave space for tile behind the sink.
        fields.update(meta['placementCm'].get(str(n),{}))
        support = meta['supports'].get(str(n))
        if support:
            fields['Support']='N'+str(support)
        else:
            fields['Y']=round(item['Y']*100,3)
        if item.get('ColorTemperatureKelvin'):
            fields.update(Brightness=meta['lightLumens'].get(str(n),round(item['Brightness']*800)),
                          ColorTemperatureKelvin=item['ColorTemperatureKelvin'])
        add('add','N'+str(n),model['ref'],fields)
    return dict(actions=actions,missing=[],note='本機 B09 北歐案例初稿。客廳配置沙發、電視與紙球燈，餐區採長凳與單椅，玄關設鞋櫃，廚房以含水槽下櫃取代原示意檯面。廚房預留洗碗機位，玄關展示格保留淨空。')
