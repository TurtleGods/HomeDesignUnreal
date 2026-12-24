import fs from 'node:fs';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {tile,meshes,fabric,save,hash} from './sofa_weave.mjs';

// AiLab 2026-12-24T06-25-11, Astra attempt 3. Keep a reproducible mesh source outside Saved.
const source=fs.readFileSync(new URL('../../SourceAssets/model-packs/sofa/source/charcoal-sofa-228-astra.glb',import.meta.url));
const end=20+source.readUInt32LE(12);
const scene=JSON.parse(source.subarray(20,end));
function read(index,width){
  const a=scene.accessors[index],v=scene.bufferViews[a.bufferView];
  assert.equal(a.componentType,width===1?5125:5126);
  assert.equal(v.byteLength,a.count*width*4);
  const start=end+8+v.byteOffset;
  return Array.from({length:a.count},(_,i)=>width===1?source.readUInt32LE(start+i*4):
    Array.from({length:width},(_,k)=>source.readFloatLE(start+(i*width+k)*4)));
}
for(const {name,primitives} of scene.meshes){
  const [{attributes,indices,material}]=primitives;
  // Retain seat, back, frame and foot slots. AiLab projects UVs in metres.
  const slot=material===3?3:name.includes('座墊')?0:name.includes('靠墊')?1:2;
  meshes.push({name,material:slot,pos:read(attributes.POSITION,3),norm:read(attributes.NORMAL,3),
    ind:read(indices,1),uv:read(attributes.TEXCOORD_0,2).map(pair=>pair.map(x=>x*1000/tile))});
}
const {abs}=Math;
const {entry,images}=fabric(false,{id:'charcoal-weave',name:'炭灰織布',tone:[54,54,59]});
const materials=['座墊','靠墊','框架'].map(part=>({name:entry.Name+'・'+part,
  pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
  normalTexture:{index:1}}));
materials.push({name:'黑色短腳',pbrMetallicRoughness:{baseColorFactor:[.008,.008,.009,1],metallicFactor:0,roughnessFactor:.65}});
const id='charcoal-sofa-228';
const def={id,name:'寬扶手三人座沙發 228 cm · '+entry.Name,file:'models/'+id+'.glb',dimensions_m:[2.28,.83,.95],
  properties:{type:'sofa',can_sit:true,seat_count:3,seat_height_ratio:45/83,seat_depth_ratio:60/95,
    seat_width_ratio:180/228,seat_back_ratio:-12.5/95},
  accuracy:'visual approximation',reference:'AiLab Astra attempt 3. User photographs and dimensions. Arm and frame heights estimated.',
  construction:{seats:3,seat_modules:2,seat_width_mm:1800,seat_depth_mm:600,seat_height_mm:450,arm_width_mm:240,front:'+Z',
    fabric:entry.Id,repeat_mm:tile}};
const glb=encodeGlb(def,meshes,materials,images,[entry.Name,entry.Name+' NormalGL',entry.Name+' ORM']);
const doc=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
const bounds=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
def.dimensions_m.forEach((size,k)=>{
  const lo=Math.min(...bounds.map(b=>b.min[k])),hi=Math.max(...bounds.map(b=>b.max[k]));
  assert(abs(hi-lo-size)<1e-6&&abs(lo+(k===1?0:size/2))<1e-6,[k,lo,hi].join(','));
});
def.sha256=hash(glb);
save(def.file,glb);
save('source/'+id+'.json',JSON.stringify(def,null,2)+'\n');
console.log(def.name,entry.Name,glb.length);
