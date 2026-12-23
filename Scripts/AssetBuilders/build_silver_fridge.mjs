import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';

const root=new URL('../../SourceAssets/pending/appliances/',import.meta.url);
import {turn} from './pendant_lathe.mjs';
const id='silver-side-by-side-fridge-912', meshes=[];
const def={id,name:'銀灰雙門對開冰箱 91.2 cm',file:'models/'+id+'.glb',
 dimensions_m:[.912,1.78,.716],properties:{type:'object',can_sit:false},
 accuracy:'visual approximation',reference:'Three product views. Door split and finish estimated.',
 construction:{static_doors:true,depth_includes_handles:true,height_includes_hinges:true}};
const materials=[
 ['Graphite case',[85,86,92],.43,.32],
 ['Satin titanium',[146,148,155],.29,.61],
 ['Polished edge',[172,174,181],.23,.7],
 ['Door return',[74,75,80],.36,.43],
 ['Rubber',[24,24,28],.68,0],
 ['Grip lining',[38,38,44],.48,.14],
 ['Plinth',[104,105,112],.39,.48]
].map(([name,rgb,roughnessFactor,metallicFactor])=>({name,pbrMetallicRoughness:{
 baseColorFactor:[...rgb.map(v=>((v/255+.055)/1.055)**2.4),1],roughnessFactor,metallicFactor}}));
// Dimensions and centres in mm, front +Z.
function part(name,w,h,d,x,y,z,mat,r=1){
 roundedBox(meshes,name,[w,h,d].map(v=>v/1000),[x,y,z].map(v=>v/1000),mat,r/1000);
}
part('Cabinet',910,1690,630,0,894,-43,0,4);
part('Seal',904,1709,16,0,898.5,280,4,2);
part('Shadow channel',62,1720,16,-34,906,295,5);
part('Toe rail',828,20,64,0,40,247,6,2);
for(const sign of [-1,1]){
 part('Hinge '+sign,94,41,178,sign*397,1759.5,180,3,3);
 part('Foot mount '+sign,67,26,583,sign*414,35,-12,4,3);
 for(const z of [-280,251]){
  turn(meshes,'Leveller '+sign+' '+z,4,[[0,0],[19,0],[21,2],[21,12],[19,14],[14,14],[14,25],[0,25]],24);
  for(const v of meshes.at(-1).pos){v[0]+=sign*.414;v[2]+=z/1000;}
 }
 for(let i=0;i<3;i++)part('Side slot '+sign+' '+i,1,3,212,sign*455,249+28*i,-222,3);
}
// Leave a finger recess behind the inner edge of each door between 870 and 1450 mm.
for(const [side,x,w,dir] of [['Left',-262,388,1],['Right',228,456,-1]]){
 const edge=x+dir*w/2;
 part(side+' shell',w-22,1734,58,x-dir*11,913,317,3,2);
 part(side+' lower return',22,824,58,edge-dir*11,458,317,3);
 part(side+' upper return',22,330,58,edge-dir*11,1615,317,3);
 part(side+' recessed pull',4,580,53,edge-dir*21,1160,319,4);
 part(side+' grip lip',9,580,12,edge-dir*5,1160,340,5,2);
 part(side+' bevel',w,1734,10,x,913,351,2,2);
 part(side+' satin face',w-3,1731,2,x,913,357,1,.6);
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
