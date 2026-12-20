import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';

const id='white-glass-cube-35';
const def={id,name:'白色單面玻璃櫃 35 cm',file:'models/'+id+'.glb',
  dimensions_m:[.35,.35,.35],properties:{type:'storage',can_sit:false},
  accuracy:'visual approximation',reference:'User photo and 35 cm cube dimensions. Hardware and panel thickness estimated.',
  construction:{front:'+Z',static_door:true,depth_includes_knob:true,panel_mm:16,glass_mm:4}};
const meshes=[];
const materials=[
  ['Warm white lacquer',[.88,.865,.815,1],.4,0],
  ['Clear glass',[.68,.74,.72,.19],.09,0],
  ['Polished nickel',[.76,.75,.71,1],.22,.94],
  ['Hinge gasket',[.073,.07,.065,1],.55,0],
  ['Glass edge',[.32,.39,.37,.48],.16,0]
].map(([name,baseColorFactor,roughnessFactor,metallicFactor])=>({
  name,pbrMetallicRoughness:{baseColorFactor,roughnessFactor,metallicFactor},
  ...(baseColorFactor[3]<1?{alphaMode:'BLEND'}:{})
}));
const mm=v=>v/1000;
function box(name,size,center,mat=0,r=.6){
  roundedBox(meshes,name,size.map(mm),center.map(mm),mat,mm(r));
  return meshes.at(-1);
}
// Mitred rails and stiles with narrow diagonal seams on the front face.
for(const s of [-1,1]){
  const rail=box(s<0?'Base':'Top',[349.6,16,350],[0,175+s*167,0]);
  const side=box(s<0?'Left':'Right',[16,349.6,350],[s*167,175,0]);
  for(const [m,u,v] of [[rail,0,1],[side,1,0]]){
    for(let i=0;i<m.pos.length;i++){
      const p=m.pos[i],n=m.norm[i],a=p[u]-(u?.175:0);
      const k=(Math.abs(p[v]-(v?.175:0))-.0002)/.1748;
      p[u]+=a*(k-1);
      n[u]/=k;
      n[v]-=n[u]*s*a/.1748;
      const l=Math.hypot(...n);
      m.norm[i]=n.map(x=>x/l);
    }
  }
}
box('Inset back',[318,318,7],[0,175,-171.5],0,.3);
box('Glass door',[313,313,4],[0,175,158],1,.85);
for(const s of [-1,1]){
  box('Polished vertical edge '+s,[.7,312,3],[s*156.7,175,158],4,.15);
  box('Polished horizontal edge '+s,[312,.7,3],[0,175+s*156.7,158],4,.15);
  const y=175+s*143;
  box('Hinge pad '+s,[20,26,1],[-145,y,160.5],3,.25);
  box('Hinge plate '+s,[19,25,3],[-145,y,162.5],2,.6);
  box('Hinge backing '+s,[20,25,4],[-145,y,154],2);
  turn(meshes,'Pivot '+s,2,[[0,y-13],[2.7,y-13],[2.7,y+13],[0,y+13]],24);
  for(const p of meshes.at(-1).pos){p[0]-=.1565;p[2]+=.16;}
}
turn(meshes,'Round pull',2,[[0,160],[6,160],[6,161],[4.2,162],[4.2,165],[5.1,166],[5.1,174.4],[4.5,175],[0,175]],40);
const pull=meshes.at(-1);
pull.pos=pull.pos.map(([x,y,z])=>[x+.128,.175-z,y]);
pull.norm=pull.norm.map(([x,y,z])=>[x,-z,y]);
const glb=encodeGlb(def,meshes,materials,[]);
const json=JSON.parse(glb.toString('utf8',20,20+glb.readUInt32LE(12)));
const bounds=json.meshes.flatMap(m=>m.primitives.map(p=>json.accessors[p.attributes.POSITION]));
for(const i of [0,1,2]){
  const lo=Math.min(...bounds.map(b=>b.min[i])),hi=Math.max(...bounds.map(b=>b.max[i]));
  assert(Math.abs(hi-lo-.35)<1e-6 && Math.abs(lo-(i===1?0:-.175))<1e-6);
}
assert.equal(json.materials[1].alphaMode,'BLEND');
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [path,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=new URL('../../SourceAssets/pending/lounge/'+path,import.meta.url);
  if(process.argv.includes('--check')) assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
}
console.log(def.name,def.dimensions_m,glb.length);
