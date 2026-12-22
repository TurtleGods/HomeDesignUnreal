import {veneer} from './console_veneer.mjs';
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';

const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);

const meshes=[],id='warm-wood-tv-console-280';
const def={id,name:'暖木色落地電視櫃 280 cm',file:'models/'+id+'.glb',dimensions_m:[2.8,.45,.40],
 properties:{type:'cabinet',can_sit:false,default_elevation_m:0,support_surface_height_m:.45},
 accuracy:'visual approximation',reference:'User measurements and photos. Estimated groove depth, divider positions and finish.',
 construction:{bays:4,static_fronts:true,plinth_mm:60,top_panels:2,recess_height_mm:64,front_mm:20}};
const materials=[
 {name:'Warm wood',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.44}},
 {name:'Dark recessed pull',pbrMetallicRoughness:{baseColorFactor:[.027,.019,.014,1],metallicFactor:0,roughnessFactor:.52}}
];
function board(name,x,y,z,w,h,d,mat=0,side=false){
 roundedBox(meshes,name,[w/1000,h/1000,d/1000],[x/1000,y/1000,z/1000],mat,.001);
 const m=meshes.at(-1);
 if(!mat)m.uv=m.pos.map(([a,b,c],i)=>{
   if(side)return [.5+b/3+Math.sign(a)*.25,.5+c/.512];
   if(Math.abs(m.norm[i][1])>.7)return [.5+a/3,.5+c/.512];
   return [.5+a/3,.96-b/.512];
 });
}

// Two matching halves with a continuous grain across the four fronts.
for(const sign of [-1,1]){
 const mid=sign*700.5;
 board('Inset base '+sign,sign*675.5,30,-12,1349,60,344);
 board('Top '+sign,mid,441,0,1399,18,400);
 board('Body '+sign,sign*691.5,246,-10,1381,372,380);
 board('Outer end '+sign,sign*1391,246,-10,18,372,380,0,true);
}
for(let i=0;i<4;i++){
 const x=(i-1.5)*700;
 board('Door '+i,x,214,190,697,308,20);
 board('Recess '+i,x,400,183,697,64,6,1);
}
const points=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((size,k)=>{
  const values=points.map(p=>p[k]),lo=k===1?0:-size/2;
  assert(Math.abs(Math.min(...values)-lo)<1e-7 && Math.abs(Math.max(...values)-lo-size)<1e-7);
});
const glb=encodeGlb(def,meshes,materials,[veneer([190,126,86])],['Continuous wood grain']);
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
