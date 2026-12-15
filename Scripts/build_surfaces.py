"""Build versioned Homeform ZIPs from Poly Haven CC0 textures (https://polyhaven.com/our-api)."""
import hashlib, json, pathlib, subprocess, zipfile
from concurrent.futures import ThreadPoolExecutor

root = pathlib.Path(__file__).resolve().parents[1] / 'Saved' / 'Materials'
cache = root / 'cache'
cache.mkdir(parents=True, exist_ok=True)
groups = {
    'wood': ('木作', 'oak_wood_planks:橡木板 herringbone_parquet:人字拼 diagonal_parquet:斜拼木地板 rectangular_parquet:矩形拼花 fine_grained_wood:細紋木 kitchen_wood:廚房木板 lacquered_cherry_wood:漆面櫻桃木 dark_wood:深色木 rosewood_veneer_02:玫瑰木皮 plywood:夾板'),
    'walls': ('牆面', 'clay_plaster:黏土灰泥 grey_plaster:灰泥 grey_plaster_02:灰泥二號 grey_plaster_03:灰泥三號 painted_plaster_wall:塗漆牆 plastered_wall:粉刷牆 blue_plaster_wall:藍灰泥 concrete_wall_004:混凝土牆 concrete_wall_007:清水混凝土 concrete_panels:水泥板'),
    'tiles': ('磚石', 'marble_01:大理石 marble_tiles:大理石磚 marble_mosaic_tiles:大理石馬賽克 long_white_tiles:長條白磚 large_grey_tiles:大灰磚 interior_tiles:室內磚 grey_tiles:灰磚 blue_floor_tiles_01:藍地磚 stone_tiles:石磚 concrete_floor_02:水泥地坪')
}

def fetch(url, name, digest=None):
    path = cache / name
    if not path.exists() or (digest and hashlib.md5(path.read_bytes()).hexdigest() != digest):
        tmp = path.with_suffix('.tmp')
        subprocess.run(['curl.exe', '-fsSL', '--retry', '2', '--max-time', '90', '-A', 'Homeform material library', url, '-o', str(tmp)], check=True)
        if digest and hashlib.md5(tmp.read_bytes()).hexdigest() != digest:
            raise ValueError(name)
        tmp.replace(path)
    return path.read_bytes()

assets = json.loads(fetch('https://api.polyhaven.com/assets?t=textures', 'assets.json'))

def prepare(pair):
    key, name = pair.split(':')
    files = json.loads(fetch('https://api.polyhaven.com/files/' + key, key + '.json'))
    size = assets[key].get('dimensions') or [1000]
    item = dict(Id=key, Name=category + ' · ' + name, DefaultSize=round(size[0]/1000, 3), NormalDepth=.65, RoughnessScale=1, MirrorRepeat=False, SampleRegion=[0,0,1,1], Sha256={}, Source='https://polyhaven.com/a/'+key)
    for field, kind in [('Color','Diffuse'), ('Normal','nor_gl'), ('Roughness','Rough')]:
        spec = files[kind]['2k']['jpg']
        if not spec['url'].startswith('https://dl.polyhaven.org/'):
            raise ValueError(spec['url'])
        filename = key + '_' + field + '.jpg'
        data = fetch(spec['url'], filename, spec['md5'])
        item[field] = filename
        item['Sha256'][filename] = hashlib.sha256(data).hexdigest()
    print(key, flush=True)
    return item

for slug, (category, names) in groups.items():
    with ThreadPoolExecutor(3) as pool:
        materials = list(pool.map(prepare, names.split()))
    manifest = dict(Format='homeform-material-pack-v1', Id='homeform-'+slug, Version='1.0.0', Name='Poly Haven · '+category, Materials=materials)
    path = root / ('Homeform-'+slug+'-1.0.0.zip')
    with zipfile.ZipFile(path, 'w') as out:
        out.writestr('catalog.json', json.dumps(manifest, ensure_ascii=False))
        out.writestr('LICENSE.txt', 'Textures by Poly Haven, CC0. https://polyhaven.com/license\n' + '\n'.join(m['Source'] for m in materials))
        for mat in materials:
            for file in mat['Sha256']:
                out.write(cache/file, file)
    path.with_suffix('.zip.sha256').write_text(hashlib.sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n', encoding='ascii')
