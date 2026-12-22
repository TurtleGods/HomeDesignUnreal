import {veneer} from './console_veneer.mjs';
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';

const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
const meshes=[],id='wood-glass-tv-console-280';
const def={id,name:'木紋黑玻璃電視櫃 280 cm',file:'models/'+id+'.glb',dimensions_m:[2.8,.45,.398],
 properties:{type:'cabinet',can_sit:false,support_surface_height_m:.45},
 accuracy:'visual approximation',reference:'User drawing and photographs. Estimated panel spacing, finishes and recessed lighting.',
 construction:{bays:4,top_mm:12,plinth_mm:52,front_grooves:2,static_fronts:true}};
function finish(name,rgb,roughnessFactor,metallicFactor=0,wood=false){
 return {name,pbrMetallicRoughness:{baseColorFactor:[...rgb,1],roughnessFactor,metallicFactor,
   ...(wood?{baseColorTexture:{index:0}}:{})}};
}
const materials=[
 finish('Warm veneer',[1,1,1],.41,0,true),
 finish('End panels and plinth',[.65,.53,.45],.45,0,true),
 finish('Charcoal satin slab',[.032,.034,.036],.42),
 finish('Black glass on dark backing',[.012,.014,.017],.085,.26),
 finish('Shadow gap',[.013,.009,.006],.6),
 {...finish('Warm diffuser',[1,.8,.6],.55),emissiveFactor:[1,.57,.29],
   extensions:{KHR_materials_emissive_strength:{emissiveStrength:8}}}
];
function box(name,mat,x,y,z,w,h,d,r=1,vertical=false){
 roundedBox(meshes,name,[w/1000,h/1000,d/1000],[x/1000,y/1000,z/1000],mat,r/1000);
 const m=meshes.at(-1);
 if(mat<2)m.uv=m.pos.map(([a,b,c])=>vertical?
   [.5+b/3+(a<0?-.3:.1),.5+c/.512]:[.5+a/3+c*.025,.94-b/.512+c*.05]);
}
box('Inset plinth',1,0,26,-20,2640,52,342);
box('Cabinet core',4,0,245,-9,2758,386,378);
for(const s of [-1,1])box('End '+s,1,s*1387,245,-9,18,386,378,1,true);
box('Top',2,0,444,0,2800,12,398,1.5);
for(let i=0;i<4;i++){
 const x=(i-1.5)*699;
 box('Glass backing '+i,4,x,388,182,695,98,4);
 box('Smoked glass '+i,3,x,388,187,693,94,6,1.1);
 box('Door backing '+i,1,x,194,187,694,284,14);
 for(let j=0;j<3;j++)box('Front '+i+' row '+j,0,x,99+j*95,196,695,93,6,.85);
}
box('Under cabinet LED',5,0,51,169,2620,2,18,.5);
const points=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((size,k)=>{
  const values=points.map(p=>p[k]),lo=k===1?0:-size/2;
  assert(Math.abs(Math.min(...values)-lo)<1e-7 && Math.abs(Math.max(...values)-lo-size)<1e-7);
});
const glb=encodeGlb(def,meshes,materials,[veneer()],['Continuous wood grain']);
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
