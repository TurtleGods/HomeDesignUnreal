import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const meshes=[];
import {roundedBox} from './rounded_box.mjs';
const box=(...args)=>roundedBox(meshes,...args);
const id='white-birch-round-table-125';
const def={id,name:'白面樺木彎腳圓桌 125 cm',file:'models/'+id+'.glb',dimensions_m:[1.25,.74,1.25],
 properties:{type:'table',can_sit:false},accuracy:'visual approximation',reference:'User photo, specified diameter and height. Estimated birch legs and 44 mm top.',
 construction:{top_thickness_m:.044,leg_count:4}};
const materials=[{name:'Blond birch',pbrMetallicRoughness:{baseColorTexture:{index:0},roughnessFactor:.45,metallicFactor:0}},
 {name:'Satin white laminate',pbrMetallicRoughness:{baseColorFactor:[.94,.935,.92,1],metallicFactor:0,roughnessFactor:.38}}];
turn(meshes,'Birch edge',0,[[0,696],[623,696],[624.5,696.5],[625,698],[625,738],[624.5,739],[623,739]],192);
turn(meshes,'White surface',1,[[623,739],[622,740],[0,740]],192);
for(let k=0;k<4;k++){
 const angle=Math.PI*(.25+k/2),c=Math.cos(angle),d=Math.sin(angle);
 const r=.064,start=.679-r,end=start+r*Math.PI/2,len=end+.11;
 box('Bent birch '+k,[.034,len,.056],[0,len/2,0],0,.0015,44);
 const m=meshes.at(-1);
 m.pos.forEach(([x,y,z],i)=>{
  const t=Math.min(Math.PI/2,Math.max(0,(y-start)/r)),a=Math.cos(t),b=Math.sin(t);
  const radius=.426+(r+x)*a-Math.max(0,y-end);
  m.pos[i]=[c*radius-d*z,Math.min(y,start)+(r+x)*b,d*radius+c*z];
  const [u,v,w]=m.norm[i],q=u*a-v*b;
  m.norm[i]=[c*q-d*w,u*b+v*a,d*q+c*w];
 });
}
const N=512,tex=Buffer.alloc(N*N*3);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
 const t=x+9*Math.sin(y*.012+x*.024)+4*Math.sin(x*.055-y*.017);
 const l=1+.018*Math.sin(.26*t)+.012*Math.sin(1.9*t)+.02*Math.sin(t*.055)+.023*Math.sin(1234*x+532*y);
 [223,197,161].forEach((v,k)=>tex[3*(y*N+x)+k]=Math.round(v*l));
}
const pts=meshes.flatMap(m=>m.pos);
for(const [i,v] of def.dimensions_m.entries()){
 const p=pts.map(a=>a[i]);console.log(i,Math.min(...p),Math.max(...p));assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<.0001);
}
const glb=encodeGlb(def,meshes,materials,[png(N,N,tex)]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const dest=new URL('../../SourceAssets/pending/lounge/'+file,import.meta.url);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(glb.length);
