import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const meshes=[];
import {roundedBox} from './rounded_box.mjs';
const box=(...args)=>roundedBox(meshes,...args);
const id='birch-bentwood-cabinet-95';
const def={id,name:'淺樺木彎腳雙門櫃 95 cm',file:'models/'+id+'.glb',dimensions_m:[.95,1,.4],
 properties:{type:'storage',can_sit:false},accuracy:'visual approximation',reference:'User photo and dimensions. Birch finish and hardware estimated.',
 construction:{body_height_m:.6,leg_height_m:.4,static_doors:true,depth_includes_key:true}};
const materials=[['Honey birch',1,.44,0],['Laminated birch',.86,.46,0],['Nickel',.74,.19,1],['Key brass',.84,.27,.87],['Reveal',.012,.6,0]].map(([name,c,roughnessFactor,metallicFactor],i)=>({name,pbrMetallicRoughness:{baseColorFactor:i===3?[c,.48,.16,1]:[c,c,c,1],roughnessFactor,metallicFactor,...(i<2?{baseColorTexture:{index:0}}:{})}}));
box('Case',[.95,.6,.355],[0,.7,-.0225],0,.0015);
box('Shadow line',[.95,.599,.002],[0,.7,.156],4);
for(const s of [-1,1]){
 box('Door '+s,[.471,.597,.018],[s*.2375,.7,.166],0,.0012);
 if(s<0)meshes.at(-1).uv.forEach(p=>p[0]=1-p[0]);
}
for(const z of [-.156,.128]){
 box('Apron '+z,[.692,.03,.046],[0,.385,z],1,.001);
 for(const s of [-1,1]){
  // Sweep a rectangular section along a straight leg and a quarter-circle bend.
  const r=.056,start=.385-r,end=start+r*Math.PI/2,len=end+.047;
  box('Bent leg '+s+' '+z,[.03,len,.046],[0,len/2,z],1,.001,36);
  const m=meshes.at(-1);
  m.pos.forEach(([x,y,z],i)=>{
   const t=Math.min(Math.PI/2,Math.max(0,(y-start)/r)),a=Math.cos(t),b=Math.sin(t);
   m.pos[i]=[s*(.392+r*a-Math.max(0,y-end))+x*a,Math.min(y,start)+r*b+s*x*b,z];
   const [u,v,w]=m.norm[i];m.norm[i]=[u*a-s*v*b,s*u*b+v*a,w];
  });
 }
}
turn(meshes,'Lock',2,[[0,174],[11,174],[12,175],[12,177],[10,179],[8,179],[8,180],[0,180]],48);
const lock=meshes.at(-1);
lock.pos=lock.pos.map(([x,y,z])=>[.036+x,.7-z,y]);
lock.norm=lock.norm.map(([x,y,z])=>[x,-z,y]);
box('Keyway',[.003,.012,.001],[.036,.7,.18],4);
box('Stem',[.002,.005,.012],[.036,.7,.186],3);
turn(meshes,'Key bow',3,Array.from({length:17},(_,i)=>[9+1.4*Math.cos(i*Math.PI/8),1.4*Math.sin(i*Math.PI/8)]),40);
const bow=meshes.at(-1);
bow.pos=bow.pos.map(([x,y,z])=>[.043+.8*x+.6*y,.7-z,.1932+.6*x-.8*y]);
bow.norm=bow.norm.map(([x,y,z])=>[.8*x+.6*y,-z,.6*x-.8*y]);
bow.ind.reverse();
const N=512,tex=Buffer.alloc(N*N*3);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
 const t=x+9*Math.sin(y*.012+x*.024)+4*Math.sin(x*.055-y*.017);
 const l=1+.018*Math.sin(.26*t)+.012*Math.sin(1.9*t)+.02*Math.sin(t*.055)+.023*Math.sin(1234*x+532*y);
 [227,177,108].forEach((v,k)=>tex[3*(y*N+x)+k]=Math.round(v*l));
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
