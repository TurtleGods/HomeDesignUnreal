import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
import {roundedBox} from './rounded_box.mjs';
const dir=new URL('../../SourceAssets/pending/wall-art/',import.meta.url);
const id='blue-organic-clock-28',meshes=[];
const def={id,name:'藍框不規則掛鐘 28 cm',file:'models/'+id+'.glb',dimensions_m:[.28,.30,.03],
 properties:{type:'object',can_sit:false,default_elevation_m:1.45},accuracy:'visual approximation',
 reference:'User photo. Static hands at 10:30, estimated depth including centre pin.'};
const materials=[['Cobalt enamel',[.006,.033,.226],.33],['Ivory dial',[.85,.715,.59],.66],['Espresso hands',[.039,.017,.011],.37]].map(([name,c,roughnessFactor])=>({name,pbrMetallicRoughness:{baseColorFactor:[...c,1],roughnessFactor,metallicFactor:0}}));
// Interpolate the asymmetric silhouette, clockwise from twelve.
const knots=[[218,50],[252,56],[290,82],[318,116],[341,147],[347,181],[339,220],[319,245],[295,262],[269,295],[245,305],[212,305],[176,293],[143,271],[125,246],[114,207],[107,158],[115,117],[138,85],[174,60]];
const P=knots.flatMap((p,i)=>Array.from({length:8},(_,j)=>p.map((b,k)=>{
 const at=d=>knots[(i+d+knots.length)%knots.length][k],a=at(-1),c=at(1),d=at(2),t=j/8;
 return b+.5*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)));
})));
for(const k of [0,1]){
 const v=P.map(p=>p[k]),lo=Math.min(...v),span=Math.max(...v)-lo;
 P.forEach(p=>p[k]=k?300*(1-(p[k]-lo)/span):280*((p[k]-lo)/span-.5));
}
const N=P.length;
function point(i,r,z){
 const [x,y]=P[(i+N)%N],l=Math.hypot(x+9,y-151);
 return [(x-r*(x+9)/l)/1000,(y-r*(y-151)/l)/1000,z/1000];
}
function strip(name,material,a,b){
 const m={name,material,pos:[],norm:[],uv:[],ind:[]};
 for(let i=0;i<N;i++){
  const [x,y]=point(i-1,...a),[u,v]=point(i+1,...a);
  const [p,q,r]=point(i,...a),[s,t,w]=point(i,...b);
  const n=[(w-r)*(v-y),(w-r)*(x-u),(u-x)*(t-q)-(v-y)*(s-p)].map(f=>-f);
  const k=i*2,l=(k+2)%(2*N);
  m.pos.push([p,q,r],[s,t,w]);m.uv.push([i/N,0],[i/N,1]);
  m.norm.push(...[0,1].map(()=>n.map(f=>f/Math.hypot(...n))));
  m.ind.push(k,k+1,l,l,k+1,l+1);
 }
 meshes.push(m);
}
const profile=[[2,-15],[0,-13],[0,5],[.6,6.4],[2,7],[24,7],[25.5,6.5],[26,5],[26,4]];
profile.slice(1).forEach((p,i)=>strip('Rim '+i,0,profile[i],p));
function disk(name,material,inset,z,sign){
 const pos=[[-.009,.151,z/1000]],ind=[];
 for(let i=0;i<N;i++){
  pos.push(point(i,inset,z));const j=(i+1)%N+1;
  ind.push(...(sign>0?[0,j,i+1]:[0,i+1,j]));
 }
 meshes.push({name,material,pos,ind,norm:pos.map(()=>[0,0,sign]),uv:pos.map(([x,y])=>[x+.5,y])});
}
disk('Back',0,2,-15,-1);disk('Face',1,26,4,1);
function bar(name,a,offset,length,width,z,mat){
 roundedBox(meshes,name,[width,length,3].map(v=>v/1000),[0,offset/1000,z/1000],mat,.00145);
 const rotate=([x,y,z])=>[x*Math.cos(a)+y*Math.sin(a),y*Math.cos(a)-x*Math.sin(a),z];
 const m=meshes.at(-1);
 m.norm=m.norm.map(rotate);m.pos=m.pos.map(rotate).map(([x,y,z])=>[x-.009,y+.151,z]);
}
for(let i=0;i<12;i++)bar('Index '+i,i*Math.PI/6,[99,96,91,99,94,86,99,91,82,87,92,99][i],26,7,5.5,0);
bar('Hour',-Math.PI/4,26,61,9,8,2);
bar('Minute',Math.PI,39,87,9,11,2);
turn(meshes,'Centre cap',0,[[0,4],[7,4],[7,13],[6,14],[4,15],[0,15]],48);
const cap=meshes.at(-1);
cap.pos=cap.pos.map(([x,y,z])=>[x-.009,.151-z,y]);cap.norm=cap.norm.map(([x,y,z])=>[x,-z,y]);
const glb=encodeGlb(def,meshes,materials,[]);
def.dimensions_m.forEach((v,k)=>{
 const p=meshes.flatMap(m=>m.pos.map(a=>a[k]));
 assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<1e-6);
});
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify({...def,pack_id:'homeform-art'},null,2))]]){
 const dest=new URL(file,dir);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(def.dimensions_m,glb.length);
