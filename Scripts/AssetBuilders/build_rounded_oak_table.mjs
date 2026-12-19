import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const meshes=[];
import {roundedBox} from './rounded_box.mjs';
const box=(...args)=>roundedBox(meshes,...args);
const id='rounded-oak-table-105';
const def={id,name:'暖橡木圓角長桌 105 cm',file:'models/'+id+'.glb',dimensions_m:[1.05,.72,.75],
 properties:{type:'table',can_sit:false},accuracy:'visual approximation',reference:'Four user photos. Estimated 21 mm board, apron and leg angles.',
 construction:{top_thickness_m:.021,texture:'SourceAssets/b03-tv/oak.png'}};
const tex=fs.readFileSync(new URL('../../SourceAssets/b03-tv/oak.png',import.meta.url));
const materials=[{name:'Warm natural oak',pbrMetallicRoughness:{baseColorTexture:{index:0},baseColorFactor:[.86,.71,.55,1],metallicFactor:0,roughnessFactor:.43}},
 {name:'Dark bolt',pbrMetallicRoughness:{baseColorFactor:[.07,.033,.018,1],metallicFactor:.75,roughnessFactor:.28}}];
// Superellipse with a softly rolled underside.
const N=192,top={name:'Oak top',material:0,pos:[],norm:[],uv:[],ind:[]};
meshes.push(top);
const rings=[[.699,.014,-90],[.6995,.01,-75],[.702,.005,-51],[.706,.002,-28],[.712,0,0],[.7185,0,0],[.7196,.0004,45],[.72,.0015,90]];
for(const [y,inset,angle] of rings){
 const a=.525-inset,b=.375-inset,h=angle*Math.PI/180;
 for(let i=0;i<N;i++){
  const t=2*Math.PI*i/N,c=Math.cos(t),s=Math.sin(t),r=(c**4+s**4)**(-.25);
  const x=a*r*c,z=b*r*s,u=c**3/a,v=s**3/b,l=Math.hypot(u,v);
  top.pos.push([x,y,z]);top.norm.push([Math.cos(h)*u/l,Math.sin(h),Math.cos(h)*v/l]);
  top.uv.push([.5+x/1.08,.5+z/1.08]);
 }
}
const last=(rings.length-1)*N;
top.pos.push([0,.699,0],[0,.72,0]);top.norm.push([0,-1,0],[0,1,0]);top.uv.push([.5,.5],[.5,.5]);
for(let i=0;i<N;i++){
 const j=(i+1)%N;
 top.ind.push(last+N,i,j,last+N+1,last+j,last+i);
 for(let k=0;k<last;k+=N)top.ind.push(k+i,k+i+N,k+j,k+j,k+i+N,k+j+N);
}
for(const s of [-1,1]){
 for(const long of [false,true]){
  box('Apron '+long+s,long?[.697,.057,.024]:[.024,.057,.411],long?[0,.6705,s*.222]:[s*.365,.6705,0],0,.0015);
  const m=meshes.at(-1);
  m.uv=m.pos.map(([x,y,z])=>[.5+(long?x:z),.48+s*.16+(long?.09:0)+y-.67]);
 }
 for(const f of [-1,1]){
  box('Splayed leg '+s+f,[.039,.699,.043],[0,.3495,0],0,.006);
  const m=meshes.at(-1);
  m.pos.forEach(([x,y,z],i)=>{
   const [a,b,c]=m.norm[i],v=b+(a*s*.052+c*f*.047)/.699,l=Math.hypot(a,v,c);
   m.norm[i]=[a/l,v/l,c/l];
   m.pos[i]=[x+s*(.417-.052*y/.699),y,z+f*(.269-.047*y/.699)];
   m.uv[i]=[.1+y,.5+s*.21+f*.09+x+z];
  });
  turn(meshes,'Side fixing '+s+f,1,[[0,0],[7,0],[7,2],[6,3],[0,3]],32);
  const bolt=meshes.at(-1);
  bolt.pos=bolt.pos.map(([x,y,z])=>[s*(.385+y),.67-s*x,f*.224+z]);
  bolt.norm=bolt.norm.map(([x,y,z])=>[s*y,-s*x,z]);
 }
}
const pts=meshes.flatMap(m=>m.pos);
for(const [i,v] of def.dimensions_m.entries()){
 const p=pts.map(a=>a[i]);console.log(i,Math.min(...p),Math.max(...p));assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<.0001);
}
const glb=encodeGlb(def,meshes,materials,[tex]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const dest=new URL('../../SourceAssets/pending/lounge/'+file,import.meta.url);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(glb.length);
