import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {interiorMaterials,hollowCabinet,doorInside,swing} from './fridge_interior.mjs';
import {recentre} from './variant.mjs';

const root=new URL('../../SourceAssets/pending/appliances/',import.meta.url);
import {turn} from './pendant_lathe.mjs';
const base='silver-side-by-side-fridge-912';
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
// The closed model is the original one. The open one keeps its outside, hollows the
// cabinet for a generic interior and swings both doors out; the application shows it in
// place of the closed model while the fridge is open.
for(const open of [false,true]){
const id=base+(open?'-open':''), meshes=[];
const def=open?{id,name:'銀灰雙門對開冰箱 91.2 cm（開門）',file:'models/'+id+'.glb',
 dimensions_m:null,properties:{type:'object',can_sit:false,variant_of:base,variant_offset_m:null,open_label:'打開冰箱門',close_label:'關上冰箱門'},
 accuracy:'visual approximation',reference:'Opened state of '+base+'. The interior is a generic layout, not taken from the product.',
 construction:{doors_open_degrees:100,generic_interior:true}}
 :{id,name:'銀灰雙門對開冰箱 91.2 cm',file:'models/'+id+'.glb',
 dimensions_m:[.912,1.78,.716],properties:{type:'object',can_sit:false},
 accuracy:'visual approximation',reference:'Three product views. Door split and finish estimated.',
 construction:{static_doors:true,depth_includes_handles:true,height_includes_hinges:true}};
// Dimensions and centres in mm, front +Z.
function part(name,w,h,d,x,y,z,mat,r=1){
 roundedBox(meshes,name,[w,h,d].map(v=>v/1000),[x,y,z].map(v=>v/1000),mat,r/1000);
}
if(open)hollowCabinet(meshes,{x0:-455,x1:455,y0:49,y1:1739,z0:-358,z1:272},-34,0,materials.length);
else{
 part('Cabinet',910,1690,630,0,894,-43,0,4);
 part('Seal',904,1709,16,0,898.5,280,4,2);
 part('Shadow channel',62,1720,16,-34,906,295,5);
}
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
 const edge=x+dir*w/2,first=meshes.length;
 part(side+' shell',w-22,1734,58,x-dir*11,913,317,3,2);
 part(side+' lower return',22,824,58,edge-dir*11,458,317,3);
 part(side+' upper return',22,330,58,edge-dir*11,1615,317,3);
 part(side+' recessed pull',4,580,53,edge-dir*21,1160,319,4);
 part(side+' grip lip',9,580,12,edge-dir*5,1160,340,5,2);
 part(side+' bevel',w,1734,10,x,913,351,2,2);
 part(side+' satin face',w-3,1731,2,x,913,357,1,.6);
 if(open){
  doorInside(meshes,side,x-w/2,x+w/2,46,1780,288,4,materials.length);
  // Each door turns about the middle of its outer edge, so it stays clear of the cabinet.
  swing(meshes,first,[-dir*.421,.323],dir*100);
 }
}
if(open)[def.dimensions_m,def.properties.variant_offset_m]=recentre(meshes);
const data=encodeGlb(def,meshes,open?[...materials,...interiorMaterials]:materials,[]);
const doc=JSON.parse(data.toString('utf8',20,20+data.readUInt32LE(12)));
const positions=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
// The open model's dimensions are rounded to 0.1 mm.
const slack=open?1e-4:1e-7;
for(const [i,size] of def.dimensions_m.entries()){
 const low=Math.min(...positions.map(a=>a.min[i])),high=Math.max(...positions.map(a=>a.max[i]));
 assert(Math.abs(low-(i===1?0:-size/2))<slack && Math.abs(high-low-size)<slack);
}
def.sha256=createHash('sha256').update(data).digest('hex');
for(const [file,bytes] of [[def.file,data],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const path=new URL(file,root);
 if(process.argv.includes('--check'))assert(fs.readFileSync(path).equals(bytes));
 else fs.writeFileSync(path,bytes);
}
console.log(def.name,def.dimensions_m,meshes.length,data.length);
}
