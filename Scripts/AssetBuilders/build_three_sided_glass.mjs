import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';

const id='black-three-sided-glass-42';
const def={id,name:'霧黑三面玻璃展示櫃 42 cm',file:'models/'+id+'.glb',
  dimensions_m:[.42,1.55,.37],properties:{type:'storage',can_sit:false},
  accuracy:'visual approximation',reference:'User dimensions override drawing overhangs. Panel thicknesses estimated.',
  construction:{front:'+Z',static_door:true,depth_includes_handle:true,clear_heights_mm:[315,340,330,330],
    inside_width_mm:385,inside_depth_mm:330,foot_clearance_mm:140,open_bottom:true}};
const meshes=[];
const materials=[
  ['Satin charcoal steel',[.013,.013,.014,1],.36,.52],
  ['Clear glazing',[.66,.76,.78,.11],.07,0],
  ['Graphite backing',[.021,.02,.019,1],.59,.12],
  ['Glass shelves',[.44,.58,.61,.24],.12,0],
  ['Tinted cut edge',[.13,.22,.23,.57],.19,0],
  ['Black hardware',[.006,.006,.007,1],.29,.38]
].map(([name,baseColorFactor,roughnessFactor,metallicFactor])=>({
  name,pbrMetallicRoughness:{baseColorFactor,roughnessFactor,metallicFactor},
  ...(baseColorFactor[3]<1?{alphaMode:'BLEND'}:{})
}));
const mm=v=>v/1000;
function box(name,size,center,mat=0,r=.6){
  roundedBox(meshes,name,size.map(mm),center.map(mm),mat,mm(r));
}
// The open rack and upper cabinet share four slender posts.
for(const s of [-1,1]){
  for(const z of [-175,163]){
    const x=s*200.5;
    box('Steel upright '+x+' '+z,[16,1523,16],[x,770.5,z],0,1.2);
    turn(meshes,'Foot '+x+' '+z,5,[[0,0],[6,0],[7,1],[7,9],[0,9]],20);
    for(const p of meshes.at(-1).pos){p[0]+=mm(x);p[2]+=mm(z);}
  }
  box('Side glazing '+s,[4,997,322],[s*194.5,1012.5,-6],1);
  for(const y of [151,503,1521.5])
    box('Side rail '+s+' '+y,[16,y>1500?21:22,322],[s*200.5,y,-6]);
}
box('Open rack',[385,22,354],[0,151,-6]);
box('Cabinet deck',[385,22,354],[0,503,-6]);
box('Header',[385,21,354],[0,1521.5,-6]);
box('Top cap',[420,18,358],[0,1541,-6],0,1.2);
box('Solid back',[385,997,5],[0,1012.5,-172.5],2);
for(const y of [847,1193]){
  box('Glass shelf '+y,[384,6,328],[0,y,-1],3,.45);
  box('Front edge '+y,[384,5,1],[0,y,163.5],4,.2);
  for(const x of [-187,187]) for(const z of [-143,141])
    box('Shelf clip '+x+' '+y+' '+z,[11,5,14],[x,y-5.5,z],5);
}
box('Front glass',[367,979,4],[0,1012.5,167],1);
for(const s of [-1,1]){
  box('Door stile '+s,[8,995,10],[s*187.5,1012.5,167]);
  box('Door rail '+s,[367,8,10],[0,1012.5+s*493.5,167]);
  box('Hinge '+s,[11,26,7],[-192,1012.5+s*454,168],5);
  box('Pull mount '+s,[6,7,9],[187,1353+s*31,176.5],5);
}
box('Vertical pull',[8,72,5],[187,1353,182.5],5,1.2);
const limits=name=>{
  const ys=meshes.find(m=>m.name===name).pos.map(p=>Math.round(p[1]*1000));
  return [Math.min(...ys),Math.max(...ys)];
};
const levels=['Header','Glass shelf 1193','Glass shelf 847','Cabinet deck','Open rack'].map(limits);
assert.deepEqual(levels.slice(1).map((b,i)=>levels[i][0]-b[1]),def.construction.clear_heights_mm);
assert.equal(levels.at(-1)[0],140);
const glb=encodeGlb(def,meshes,materials,[]);
const json=JSON.parse(glb.toString('utf8',20,20+glb.readUInt32LE(12)));
const bounds=json.meshes.flatMap(m=>m.primitives.map(p=>json.accessors[p.attributes.POSITION]));
for(const i of [0,1,2]){
  const lo=Math.min(...bounds.map(b=>b.min[i])),hi=Math.max(...bounds.map(b=>b.max[i]));
  assert(Math.abs(hi-lo-def.dimensions_m[i])<1e-6 && Math.abs(lo-(i===1?0:-def.dimensions_m[i]/2))<1e-6);
}
assert.equal(json.materials[1].alphaMode,'BLEND');
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [path,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=new URL('../../SourceAssets/pending/lounge/'+path,import.meta.url);
  if(process.argv.includes('--check')) assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
}
console.log(def.name,def.dimensions_m,glb.length);
