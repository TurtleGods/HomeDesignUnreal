import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {png,zip} from './furniture_assets.mjs';

const sofa=new URL('../../SourceAssets/model-packs/sofa/',import.meta.url);
const output=new URL('../../Saved/Release/',import.meta.url);
const read=file=>fs.readFileSync(new URL(file,sofa));
const sha=b=>createHash('sha256').update(b).digest('hex');
// A general fabric pack: it starts with the sofa pack's upholstery, and other fabrics can join it later.
const catalog={Format:'homeform-material-pack-v1',Id:'homeform-fabrics',Version:'1.1.0',Name:'布料',Materials:[]};
const files=new Map();
function add(entry,images,tone,tags){
  for(const key of ['Color','Normal','Roughness']){
    const name=entry[key],bytes=images[key];
    assert(!files.has(name)&&!name.includes('/'));
    assert.equal(bytes.toString('ascii',1,4),'PNG');
    if(entry.Sha256[name])assert.equal(sha(bytes),entry.Sha256[name]);
    entry.Sha256[name]=sha(bytes);
    files.set(name,bytes);
  }
  catalog.Materials.push({...entry,Category:'布料',Tone:tone,Keywords:'沙發 布料 sofa fabric '+tags});
}
for(const [id,tone,tags] of [
  ['olive-corduroy','綠','橄欖綠 燈芯絨 條絨 olive corduroy'],
  ['navy-fine-weave','藍','深藍 細織 海軍藍 navy'],
  ['ink-green-weave','綠','墨綠 粗織 green'],
  ['teddy-olive','綠','泰迪 圈絨 橄欖綠 teddy boucle']
]){
  const dir='fabrics/'+id+'/';
  const entry=JSON.parse(read(dir+'material.json'));
  add(entry,{Color:read(dir+entry.Color),Normal:read(dir+entry.Normal),Roughness:read(dir+entry.Roughness)},tone,tags);
}
// Fabrics that belong to no model pack. These two replace the 512 px weave and velvet of the
// retired Warm Living pack; build_melange_weave.mjs and build_corduroy.mjs generate them.
const own=new URL('../../SourceAssets/material-packs/fabrics/',import.meta.url);
for(const [id,tone,tags] of [
  ['charcoal-melange-weave','灰','深灰 編織 混色 炭灰 charcoal melange'],
  ['orange-corduroy','橘','橘 燈芯絨 絨布 corduroy']
]){
  const file=name=>fs.readFileSync(new URL(id+'/'+name,own));
  const entry=JSON.parse(file('material.json'));
  add(entry,{Color:file(entry.Color),Normal:file(entry.Normal),Roughness:file(entry.Roughness)},tone,tags);
}

// The original charcoal model stores both PNGs in its GLB and uses scalar roughness.
const b=read('models/soft-sofa-charcoal-230.glb');
const end=20+b.readUInt32LE(12),doc=JSON.parse(b.subarray(20,end));
function texture(ref){
  const image=doc.images[doc.textures[ref.index].source];
  const view=doc.bufferViews[image.bufferView],offset=end+8+(view.byteOffset??0);
  return b.subarray(offset,offset+view.byteLength);
}
const {normalTexture,pbrMetallicRoughness:pbr}=doc.materials[0];
const tile=JSON.parse(read('source/sofa-230.json')).fabric.tile_m;
add({Id:'charcoal-weave',Name:'深灰織布',DefaultSize:tile,DefaultHeight:tile,
  NormalDepth:normalTexture.scale,RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],
  Color:'Charcoal_Color.png',Normal:'Charcoal_NormalGL.png',Roughness:'Charcoal_Roughness.png',Sha256:{}},
  {Color:texture(pbr.baseColorTexture),Normal:texture(normalTexture),
   Roughness:png(64,64,Buffer.alloc(64*64*3,Math.round(255*pbr.roughnessFactor)))},'灰','深灰 炭灰 charcoal');
if(process.argv.includes("--check")){
  console.log(catalog.Materials.map(m=>m.Id));
  process.exit(0);
}
const archive=zip([['catalog.json',Buffer.from(JSON.stringify(catalog,null,2)+'\n')],...files]);
const name=catalog.Id+'-'+catalog.Version+'.zip';
fs.mkdirSync(output,{recursive:true});
fs.writeFileSync(new URL(name,output),archive);
fs.writeFileSync(new URL(name+'.sha256',output),sha(archive)+'  '+name+'\n');
console.log(name,archive.length,sha(archive));
