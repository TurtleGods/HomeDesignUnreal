import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {interiorMaterials,hollowCabinet,doorInside,swing} from './fridge_interior.mjs';
import {recentre} from './variant.mjs';

const root=new URL('../../SourceAssets/pending/appliances/',import.meta.url);
const base='black-glass-fridge-913';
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
// The closed model is the original one. The open one keeps its outside, hollows the
// case for a generic interior and swings both doors out; the application shows it in
// place of the closed model while the fridge is open.
for(const open of [false,true]){
const id=base+(open?'-open':''), meshes=[];
const def=open?{id,name:'玻璃黑雙門對開冰箱 91.3 cm（開門）',file:'models/'+id+'.glb',
 dimensions_m:null,properties:{type:'object',can_sit:false,variant_of:base,variant_offset_m:null,open_label:'打開冰箱門',close_label:'關上冰箱門'},
 accuracy:'visual approximation',reference:'Opened state of '+base+'. The interior is a generic layout, not taken from the product.',
 construction:{doors_open_degrees:100,generic_interior:true}}
 :{id,name:'玻璃黑雙門對開冰箱 91.3 cm',file:'models/'+id+'.glb',
 dimensions_m:[.913,1.79,.735],properties:{type:'object',can_sit:false},
 accuracy:'visual approximation',reference:'Two product photos, unlit right glass.',
 construction:{static_doors:true,depth_includes_doors:true}};
// Dimensions and centres in mm, front +Z.
function part(name,w,h,d,x,y,z,mat,r=1){
 roundedBox(meshes,name,[w,h,d].map(v=>v/1000),[x,y,z].map(v=>v/1000),mat,r/1000);
}
if(open)hollowCabinet(meshes,{x0:-455,x1:455,y0:30,y1:1739,z0:-367.5,z1:288.5},-50,0,materials.length);
else part('Insulated case',910,1709,656,0,884.5,-39.5,0,5);
part('Base',863,29,614,0,32.5,-23,4,3);
if(!open){
 part('Door seal',902,1722,17,0,895,297,4,2);
 part('Grip channel',902,56,33,0,822,322,6,2);
 part('Centre mullion',9,52,22,-50,822,347,4);
}
for(const s of [-1,1]){
 for(const z of [-304,288])part('Foot '+s+' '+z,48,21,53,s*404,10.5,z,4,5);
 part('Hinge cover '+s,90,43,152,s*390,1760.5,229,0,4);
 for(let i=0;i<9;i++)part('Vent '+s+' '+i,1.5,4,71,s*455.5,105+9*i,-284,4,.4);
}
// Two vertical leaves with a continuous centre seam and inset horizontal pulls.
for(const [side,x,w] of [['Left',-254.5,404],['Right',204.5,504]]){
 const first=meshes.length;
 part(side+' lower',w,764,62,x,412,336.5,1,3);
 part(side+' lower lip',w-5,9,29,x,798.5,351,5,1.5);
 part(side+' upper lip',w-5,6,29,x,841,351,0);
 if(side==='Left')part('Left upper',w,946,62,x,1317,336.5,1,3);
 else{
  part('Right upper',w,946,56,x,1317,333.5,0,3);
  part('Black glass fascia',w-2,944,5,x,1317,364,2,1.5);
  part('Unlit window',302,686,1.5,x,1296,366.75,3,.45);
 }
 if(open){
  part(side+' grip channel',w-2,56,33,x,822,322,6,2);
  doorInside(meshes,side,x-w/2,x+w/2,30,1790,305.5,4,materials.length);
  // Each door turns about the middle of its outer edge, so it stays clear of the case.
  const out=side==='Left'?-1:1;
  swing(meshes,first,[out*.4255,.3365],-out*100);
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
