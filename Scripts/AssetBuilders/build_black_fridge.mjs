import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';

const root=new URL('../../SourceAssets/pending/appliances/',import.meta.url);
const id='black-glass-fridge-913', meshes=[];
const def={id,name:'玻璃黑雙門對開冰箱 91.3 cm',file:'models/'+id+'.glb',
 dimensions_m:[.913,1.79,.735],properties:{type:'object',can_sit:false},
 accuracy:'visual approximation',reference:'Two product photos, unlit right glass.',
 construction:{static_doors:true,depth_includes_doors:true}};
const materials=[
 ['Graphite enamel',[43,44,47],.43,.26],
 ['Satin charcoal',[62,63,67],.34,.38],
 ['Black glass',[27,28,32],.105,0],
 ['Smoked viewing panel',[45,47,52],.085,0],
 ['Gasket',[15,15,17],.68,0],
 ['Brushed trim',[148,150,154],.26,.78],
 ['Handle recess',[33,33,36],.32,.35]
].map(([name,rgb,roughnessFactor,metallicFactor])=>({name,pbrMetallicRoughness:{
 baseColorFactor:[...rgb.map(v=>((v/255+.055)/1.055)**2.4),1],roughnessFactor,metallicFactor}}));
// Dimensions and centres in mm, front +Z.
function part(name,w,h,d,x,y,z,mat,r=1){
 roundedBox(meshes,name,[w,h,d].map(v=>v/1000),[x,y,z].map(v=>v/1000),mat,r/1000);
}
part('Insulated case',910,1709,656,0,884.5,-39.5,0,5);
part('Base',863,29,614,0,32.5,-23,4,3);
part('Door seal',902,1722,17,0,895,297,4,2);
part('Grip channel',902,56,33,0,822,322,6,2);
part('Centre mullion',9,52,22,-50,822,347,4);
for(const s of [-1,1]){
 for(const z of [-304,288])part('Foot '+s+' '+z,48,21,53,s*404,10.5,z,4,5);
 part('Hinge cover '+s,90,43,152,s*390,1760.5,229,0,4);
 for(let i=0;i<9;i++)part('Vent '+s+' '+i,1.5,4,71,s*455.5,105+9*i,-284,4,.4);
}
// Two vertical leaves with a continuous centre seam and inset horizontal pulls.
for(const [side,x,w] of [['Left',-254.5,404],['Right',204.5,504]]){
 part(side+' lower',w,764,62,x,412,336.5,1,3);
 part(side+' lower lip',w-5,9,29,x,798.5,351,5,1.5);
 part(side+' upper lip',w-5,6,29,x,841,351,0);
 if(side==='Left')part('Left upper',w,946,62,x,1317,336.5,1,3);
 else{
  part('Right upper',w,946,56,x,1317,333.5,0,3);
  part('Black glass fascia',w-2,944,5,x,1317,364,2,1.5);
  part('Unlit window',302,686,1.5,x,1296,366.75,3,.45);
 }
}
const data=encodeGlb(def,meshes,materials,[]);
const doc=JSON.parse(data.toString('utf8',20,20+data.readUInt32LE(12)));
const positions=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
for(const [i,size] of def.dimensions_m.entries()){
 const low=Math.min(...positions.map(a=>a.min[i])),high=Math.max(...positions.map(a=>a.max[i]));
 assert(Math.abs(low-(i===1?0:-size/2))<1e-7 && Math.abs(high-low-size)<1e-7);
}
def.sha256=createHash('sha256').update(data).digest('hex');
for(const [file,bytes] of [[def.file,data],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const path=new URL(file,root);
 if(process.argv.includes('--check'))assert(fs.readFileSync(path).equals(bytes));
 else fs.writeFileSync(path,bytes);
}
console.log(def.name,def.dimensions_m,meshes.length,data.length);
