"""Merge the staged December furniture, wall art and tile releases."""
from pathlib import Path
import hashlib,json,shutil,zipfile
root=Path(__file__).resolve().parents[2]
assets=root/'SourceAssets'
saved=root/'Saved'
pending=assets/'pending'
release=saved/'Release'
release.mkdir(exist_ok=True)
def read(p): return json.loads(p.read_text(encoding='utf-8-sig'))
def write(p,obj):
    p.parent.mkdir(parents=True,exist_ok=True)
    p.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+'\n',encoding='utf8',newline='\n')
def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def copy(p,q,sha):
    if q.exists() and digest(q)==sha: return
    assert digest(p)==sha,p
    q.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(p,q)
for slug,stage,base,version in [('lounge','lounge','1.16.0','1.19.0'),('art','wall-art','1.0.0','1.1.0')]:
    src=pending/stage
    old=saved/'model-packs'/('homeform-'+slug)/base
    out=assets/'model-packs'/slug
    catalog=out/'catalog.json'
    cat=read(catalog if catalog.exists() and read(catalog)['version']==version else old/'catalog.json')
    cat['version']=version
    if slug=='art': cat['name']='Homeform · 壁畫與掛飾'
    entries={m['id']:m for m in cat['models']}
    for m in entries.values():
        copy(old/m['file'],out/m['file'],m['sha256'])
        p=old/'source'/(m['id']+'.json')
        if p.exists() and m['id'] in ['platform-bed-oak-152','wardrobe-white-doors-60']:
            write(out/'source'/p.name,read(p))
    for p in sorted((src/'source').glob('*.json')):
        m=read(p)
        copy(src/m['file'],out/m['file'],m['sha256'])
        write(out/'source'/p.name,m)
        entries[m['id']]=m
    if slug=='lounge':
        for key,suffix,preview,name in [('chrome-dome-pendant-16','cobalt','cobalt-dome-16','鈷藍半球吊燈 16 cm'),('oak-tube-chair-525','chrome','oak-chrome','淺橡木彎管椅 52.5 cm · 鍍鉻')]:
            variant=key+'-'+suffix
            p=saved/(preview+'.glb')
            m=dict(entries[key],id=variant,name=name,file='models/'+variant+'.glb',sha256=digest(p))
            copy(p,out/m['file'],m['sha256'])
            write(out/'source'/(variant+'.json'),dict(m,finish=read(src/'materials'/(variant+'.json'))))
            entries[variant]=m
    cat['models']=list(entries.values())
    assert len(entries)==(65 if slug=='lounge' else 3)
    write(catalog,cat)
    print(slug,len(entries))
old=saved/'model-packs/.materials/homeform-tiles@1.0.0'
out=assets/'material-packs/tiles'
src=pending/'materials/green-kitkat'
manifest=read(old/'catalog.json')
manifest.update(Version='1.1.0',Name='磚石與釉面磁磚')
manifest['Materials'].append(read(src/'material.json'))
write(out/'catalog.json',manifest)
target=out/'Homeform-tiles-1.1.0.zip'
with zipfile.ZipFile(target,'w') as z:
    z.write(out/'catalog.json','catalog.json')
    z.writestr('LICENSE.txt','Poly Haven textures are CC0. https://polyhaven.com/license\nGreenKitkat is procedural Homeform artwork.\n')
    for mat in manifest['Materials']:
        for file,sha in mat['Sha256'].items():
            p=(src if mat['Id']=='green-kitkat' else old)/file
            assert digest(p)==sha,p
            z.write(p,file)
check=target.with_suffix('.zip.sha256')
check.write_text(digest(target)+'  '+target.name+'\n',encoding='ascii')
for p in (target,check): shutil.copyfile(p,release/p.name)
print('tiles',len(manifest['Materials']))
