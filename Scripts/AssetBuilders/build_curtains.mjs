import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb,png} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';
const root=new URL('../../SourceAssets/pending/lounge/',import.meta.url);
const {sin,cos,PI}=Math;
const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
for(const wave of [false,true]){
 const meshes=[],id=wave?'ivory-wave-curtain-275':'daylight-roman-blind-275';
 const depth=wave?.14:.08;
 const def={id,name:wave?'米白波浪摺紗窗簾 275 cm':'天光白透景羅馬窗簾 275 cm',file:'models/'+id+'.glb',
 dimensions_m:[2.75,1.85,depth],accuracy:'visual approximation',reference:'User photos. Static drape, estimated opacity and hardware.',
 properties:{type:'object',can_sit:false,default_elevation_m:.66,ceiling_offset_m:.49},
 construction:{static:true,folds:wave?16:5,opacity:wave?.81:.74}};
 const cloth=(name,alpha)=>({name,alphaMode:'BLEND',doubleSided:true,pbrMetallicRoughness:{
  baseColorFactor:[1,1,1,alpha],baseColorTexture:{index:0},roughnessFactor:.95,metallicFactor:0}});
 const materials=[cloth(wave?'Ivory voile':'Daylight linen',def.construction.opacity),cloth('Double hem',.94),
 {name:'White coated rail',pbrMetallicRoughness:{baseColorFactor:[.88,.87,.83,1],metallicFactor:.14,roughnessFactor:.45}}];
 const N=512,tex=Buffer.alloc(N*N*3);
 let seed=137;const noise=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296-.5);
 const yarn=Array.from({length:N},noise);
 for(let y=0;y<N;y++)for(let x=0;x<N;x++){
  let l=7*noise()+3*cos(x*PI)+2*cos(y*PI)+(wave?6:10)*yarn[y]+4*yarn[x];
  if(!wave&&yarn[y]>.32)l-=12*(1+sin(x*.13+y));
  (wave?[243,240,228]:[242,240,234]).forEach((v,k)=>tex[3*(y*N+x)+k]=Math.min(255,Math.round(v+l)));
 }
 function grid(name,material,n,m,point){
  const mesh={name,material,pos:[],norm:[],uv:[],ind:[]}, {pos,norm,uv,ind}=mesh;
  for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
   const p=point(i/n,j/m);pos.push(p);uv.push([p[0]*(wave?3.5:2.5),-p[1]*2.5]);
  }
  for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
   const k=j*(n+1)+i,l=k+n+1;
   const dx=sub(pos[k+(i<n)],pos[k-(i>0)]),dy=sub(pos[k+(j<m)*(n+1)],pos[k-(j>0)*(n+1)]);
   const q=cross(dx,dy);norm.push(q.map(v=>v/Math.hypot(...q)));
   if(i<n&&j<m)ind.push(k,k+1,l,l,k+1,l+1);
  }
  meshes.push(mesh);
 }
 const box=(name,size,p)=>roundedBox(meshes,name,size,p,2,.002);
 if(wave){
  box('Track',[2.75,.026,.041],[0,1.837,0]);
  function drape(u,v){
   const t=32*PI*u,phase=t+.33*sin(19*u+v)+.5*(1-v)*sin(41*u+3*v)+.15*sin(2*t)*v;
   const z=(.054+.006*sin(33*u+v)+.006*v)*sin(phase)+.003*sin(3*phase+v);
   const y=1.825*v+.004*(1-v)*(1+sin(t+.7))+.004*(1-v)**3*sin(38*u);
   return [(u-.5)*2.742,y,z];
  }
  for(const [name,mat,a,b,m] of [['Lower hem',1,0,.033,3],['Soft vertical folds',0,.033,.963,44],['Gathered heading',1,.963,1,4]])
   grid(name,mat,384,m,(u,v)=>drape(u,a+(b-a)*v));
  const points=meshes.slice(1).flatMap(m=>m.pos);
  for(const [axis,lo,hi] of [[1,0,1.825],[2,-.07,.07]]){
   const values=points.map(p=>p[axis]),min=Math.min(...values),max=Math.max(...values);
   for(const p of points)p[axis]=lo+(hi-lo)*(p[axis]-min)/(max-min);
  }
 }else{
  box('Cassette',[2.75,.073,.08],[0,1.8135,0]);
  box('Weighted bottom',[2.702,.026,.018],[0,.013,.013]);
  for(let i=0;i<5;i++){
   const y=.023+i*.351;
   grid('Roman panel '+i,0,64,20,(u,v)=>[(u-.5)*2.702,y+.351*v,.011+.009*sin(PI*v)+.0014*sin(21*u+v)]);
   grid('Fold seam '+i,1,64,2,(u,v)=>[(u-.5)*2.702,y+.008*(v-.5),.013+.002*sin(v*PI)]);
  }
  grid('Vertical join',1,1,120,(u,v)=>[(u-.5)*.008,.024+1.753*v,.023]);
  for(const x of [1.357,1.367]){
   turn(meshes,'Pull cord',2,[[0,730],[1.4,730],[1.4,1778],[0,1778]],12);
   meshes.at(-1).pos.forEach(p=>p[0]+=x);
  }
  turn(meshes,'Cord weight',2,[[0,654],[9,654],[11,657],[11,734],[9,739],[0,739]],32);
  meshes.at(-1).pos.forEach(p=>p[0]+=1.362);
 }
 const pts=meshes.flatMap(m=>m.pos);
 def.dimensions_m.forEach((v,i)=>{const p=pts.map(a=>a[i]);assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<1e-6)});
 const glb=encodeGlb(def,meshes,materials,[png(N,N,tex)]);
 def.sha256=createHash('sha256').update(glb).digest('hex');
 for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
  const dest=new URL(file,root);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
 }
 console.log(id,glb.length);
}
