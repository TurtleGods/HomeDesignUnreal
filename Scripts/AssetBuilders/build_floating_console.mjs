import {veneer} from './console_veneer.mjs';
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';

const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);

const meshes=[],id='floating-oak-tv-console-220';
const def={id,name:'淺木紋懸浮電視櫃 220 cm',file:'models/'+id+'.glb',dimensions_m:[2.2,.28,.42],
 properties:{type:'cabinet',can_sit:false,default_elevation_m:.15,support_surface_height_m:.28},
 accuracy:'visual approximation',reference:'User measurements and photos. Estimated groove depth, divider positions and finish.',
 construction:{bays:4,static_fronts:true,recess_height_mm:36,front_mm:20}};
const materials=[
 {name:'Light oak',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.44}},
 {name:'Dark recessed pull',pbrMetallicRoughness:{baseColorFactor:[.027,.019,.014,1],metallicFactor:0,roughnessFactor:.52}}
];
function board(name,x,y,z,w,h,d,mat=0,side=false){
 roundedBox(meshes,name,[w/1000,h/1000,d/1000],[x/1000,y/1000,z/1000],mat,.001);
 const m=meshes.at(-1);
 if(!mat)m.uv=m.pos.map(([a,b,c],i)=>{
   if(side)return [.5+b/3+Math.sign(a)*.25,.5+c/.512];
   if(Math.abs(m.norm[i][1])>.7)return [.5+a/2.4,.5+c/.512];
   return [.5+a/2.4,.84-b/.42];
 });
}
// The origin stays at the underside. The placement system adds the wall clearance.
board('Carcass',0,140,-10,2164,280,400);
for(const sign of [-1,1]){
 board('End panel '+sign,sign*1091,140,-10,18,280,400,0,true);
}
const edges=[-1100,-525,-45,465,1100];
for(let i=0;i<4;i++){
 const x=(edges[i]+edges[i+1])/2,w=edges[i+1]-edges[i]-3;
 board('Lower front '+i,x,92,200,w,184,20);
 board('Upper front '+i,x,250,200,w,60,20);
 board('Finger pull '+i,x,202,193,w,36,6,1);
}
const points=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((size,k)=>{
  const values=points.map(p=>p[k]),lo=k===1?0:-size/2;
  assert(Math.abs(Math.min(...values)-lo)<1e-7 && Math.abs(Math.max(...values)-lo-size)<1e-7);
});
const glb=encodeGlb(def,meshes,materials,[veneer([222,174,125])],['Continuous wood grain']);
def.sha256=createHash('sha256').update(glb).digest('hex');
const catalog=JSON.parse(fs.readFileSync(new URL('catalog.json',root),'utf8'));
const index=catalog.models.findIndex(m=>m.id===id);
catalog.models[index<0?catalog.models.length:index]=def;
const json=obj=>Buffer.from(JSON.stringify(obj,null,2)+'\n');
for(const [path,data] of [[def.file,glb],['source/'+id+'.json',json(def)],['catalog.json',json(catalog)]]){
  const file=new URL(path,root);
  if(process.argv.includes('--check'))assert(fs.readFileSync(file).equals(data),path);
  else fs.writeFileSync(file,data);
}
console.log(def.name,def.dimensions_m,glb.length);
