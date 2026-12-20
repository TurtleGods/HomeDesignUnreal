import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';

const id='black-double-glass-80';
const def={id,name:'霧黑雙門三層玻璃展示櫃 80 cm',file:'models/'+id+'.glb',
  dimensions_m:[.8,1.2,.37],properties:{type:'storage',can_sit:false},
  accuracy:'visual approximation',reference:'User dimensions override drawing overhangs. Panel thicknesses estimated.',
  construction:{front:'+Z',static_door:true,doors:2,depth_includes_handle:true,clear_heights_mm:[310,330,340],
    inside_width_mm:760,inside_depth_mm:330,foot_clearance_mm:140,open_bottom:false}};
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
// Dimensions in mm, including the paired folded pulls at the front.
for(const s of [-1,1]){
  const x=s*389;
  for(const z of [-175,163]){
    box('Corner post '+x+' '+z,[18,1171,16],[x,594.5,z],0,1);
    turn(meshes,'Glide '+x+' '+z,5,[[0,0],[6,0],[7,1],[7,9],[0,9]],20);
    for(const p of meshes.at(-1).pos){p[0]+=mm(x);p[2]+=mm(z);}
  }
  box('Side pane '+s,[4,992,322],[382*s,662,-6],1);
  box('Side base '+s,[18,26,322],[x,153,-6]);
  box('Side crown '+s,[18,22,322],[x,1169,-6]);
  box('Door glass '+s,[361,974,4],[190*s,662,167],1);
  for(const u of [5.5,374.5])
    box('Stile '+s+' '+u,[8,990,10],[u*s,662,167]);
  for(const y of [171,1153]){
    box('Door rail '+s+' '+y,[361,8,10],[190*s,y,167]);
    box('Pivot '+s+' '+y,[10,18,7],[379*s,y+(y<662?16:-16),168],5);
  }
  box('Pull return '+s,[2.5,68,10],[3*s,1010,177],5);
  // Rounded outer corners and straight inner lips facing the centre gap.
  box('Pull face '+s,[13,72,3],[8*s,1010,183.5],5,.8);
  const m=meshes.at(-1);
  for(let i=0;i<m.pos.length;i++){
    const p=m.pos[i],n=m.norm[i];
    const dx=s*p[0]-.0085,dy=Math.abs(p[1]-1.01)-.030;
    if(dx<=0 || dy<=0) continue;
    const len=Math.hypot(dx,dy),scale=Math.max(dx,dy)/len;
    p[0]=s*(.0085+dx*scale);
    p[1]=1.01+Math.sign(p[1]-1.01)*(.030+dy*scale);
    const k=Math.hypot(n[0],n[1])/len;
    n[0]=s*dx*k;n[1]=Math.sign(p[1]-1.01)*dy*k;
  }
}
box('Top cap',[800,20,358],[0,1190,-6],0,1);
box('Header',[760,22,354],[0,1169,-6]);
box('Solid back',[760,992,5],[0,662,-172.5],2);
box('Cabinet deck',[760,26,354],[0,153,-6]);
for(const y of [509,845]){
  box('Glass shelf '+y,[759,6,328],[0,y,-1],3,.4);
  box('Polished edge '+y,[759,5,1],[0,y,163.5],4,.2);
  for(const x of [-374,374]) for(const z of [-143,141])
    box('Shelf clip '+x+' '+y+' '+z,[12,5,14],[x,y-5.5,z],5);
}
const limits=name=>{
  const ys=meshes.find(m=>m.name===name).pos.map(p=>Math.round(p[1]*1000));
  return [Math.min(...ys),Math.max(...ys)];
};
const levels=['Header','Glass shelf 845','Glass shelf 509','Cabinet deck'].map(limits);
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
