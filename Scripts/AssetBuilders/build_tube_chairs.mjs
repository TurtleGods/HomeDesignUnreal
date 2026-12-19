import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
const root=fileURLToPath(new URL('../../SourceAssets/pending/lounge/',import.meta.url));
const sub=(a,b)=>a.map((x,i)=>x-b[i]),unit=a=>a.map(x=>x/Math.hypot(...a));
const cross=([a,b,c],[d,e,f])=>[b*f-c*e,c*d-a*f,a*e-b*d];
const mix=(a,b,t)=>a.map((x,i)=>x+(b[i]-x)*t);
const range=(n,f)=>Array.from({length:n+1},(_,i)=>f(i/n));
function save(file,data){
 const dest=path.resolve(root,file);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(Buffer.from(data)),file);
 else {fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,data);}
}
function grain(dark){
 const rgb=Buffer.alloc(512*512*3);
 let seed=421;
 const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296-.5);
 const bands=range(511,rand);
 for(let y=0;y<512;y++)for(let x=0;x<512;x++){
  const t=x+3*Math.sin(.013*y+.034*x)+.012*y;
  const l=1+.08*Math.sin(.31*t+Math.sin(t*.1))+.13*bands[Math.floor(t+512)%512]+.065*rand()+.03*Math.sin(2*t);
  (dark?[119,78,61]:[217,192,160]).forEach((c,k)=>rgb[(512*y+x)*3+k]=c*l);
 }
 return png(512,512,rgb);
}
for(const arms of [false,true]){
 const meshes=[],H=arms?775:765,D=arms?262.5:250,W=arms?280:262.5;
 const id=arms?'walnut-tube-armchair-56':'oak-tube-chair-525';
 const def={id,name:arms?'胡桃木彎管扶手椅 56 cm':'淺橡木彎管椅 52.5 cm',file:'models/'+id+'.glb',
 dimensions_m:[W/500,H/1000,D/500],accuracy:'visual approximation',reference:'User photos and dimensions. Inferred veneer, bends and hardware.',
 properties:{type:'chair',can_sit:true,seat_height_ratio:460/H,seat_back_ratio:-.31,seat_width_ratio:440/(2*W),seat_depth_ratio:400/(2*D)},
 construction:{seat_height_m:.46,armrests:arms}};
 const materials=[{name:arms?'Walnut veneer':'Pale oak veneer',pbrMetallicRoughness:{baseColorTexture:{index:0},roughnessFactor:.43,metallicFactor:0}},
 {name:'Black enamel',pbrMetallicRoughness:{baseColorFactor:[.009,.009,.01,1],roughnessFactor:.26,metallicFactor:.46}},
 {name:'Rubber',pbrMetallicRoughness:{baseColorFactor:[.014,.013,.012,1],roughnessFactor:.76,metallicFactor:0}}];
 function grid(name,mat,n,m,fn,flip=false){
  const mesh={name,material:mat,pos:[],norm:[],uv:[],ind:[]};
  const {pos,norm,uv,ind}=mesh;
  for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
   const p=fn(i/n,j/m);pos.push(p.map(v=>v/1000));
   uv.push(mat?[i/n,j/m]:[.5+p[0]/530,name.startsWith('Back')?(p[1]-550)/530:.5+p[2]/530]);
  }
  for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
   const k=j*(n+1)+i,l=k+n+1;
   const dx=sub(pos[k+(i<n)],pos[k-(i>0)]),dy=sub(pos[k+(j<m)*(n+1)],pos[k-(j>0)*(n+1)]);
   norm.push(unit(flip?cross(dy,dx):cross(dx,dy)));
   if(i<n&&j<m)ind.push(...(flip?[k,l,k+1,l,l+1,k+1]:[k,k+1,l,l,k+1,l+1]));
  }
  meshes.push(mesh);
 }
 const backZ=(x,y)=>-D+12+.19*(H-y)+47*(x/220)**2;
 for(const back of [false,true]){
  const label=back?'Back':'Seat';
  function panel(u,v,h){
   let x=(2*u-1)*(back?195+28*v:223),y=(2*v-1)*(back?73:205);
   const r=back?39:85,dx=Math.max(0,Math.abs(x)-(back?195+28*v:223)+r),dy=Math.max(0,Math.abs(y)-(back?73:205)+r);
   const f=1-Math.sqrt(1-.5*(dy/r)**2),g=1-Math.sqrt(1-.5*(dx/r)**2);
   x-=Math.sign(x)*dx*f;y-=Math.sign(y)*dy*g;
   if(back){y+=H-73;return [x,y,backZ(x,y)+h];}
   const z=D-205-y;
   return [x,460+29*(x/223)**2-16*Math.max(0,(z-D+65)/65)**2+h,z];
  }
  grid(label+' face',0,64,56,(u,v)=>panel(u,v,0));
  grid(label+' reverse',0,64,56,(u,v)=>panel(u,v,-10),true);
  const edges=[t=>[t,0],t=>[1,t],t=>[1-t,1],t=>[0,1-t]];
  edges.forEach((edge,i)=>grid(label+' edge '+i,0,i%2?56:64,1,(u,v)=>panel(...edge(u),-10*v),true));
 }
 function tube(name,pts,r=8,mat=1){
  const rows=[];
  let axis=Math.abs(pts[1][0]-pts[0][0])>Math.abs(pts[1][1]-pts[0][1])?[0,1,0]:[1,0,0];
  for(let i=0;i<pts.length;i++){
   const t=unit(sub(pts[Math.min(i+1,pts.length-1)],pts[Math.max(0,i-1)]));
   const b=unit(cross(t,axis));axis=cross(b,t);rows.push([axis,b]);
  }
  grid(name,mat,24,pts.length-1,(u,v)=>{
   const i=Math.round(v*(pts.length-1)),[a,b]=rows[i],t=u*2*Math.PI;
   return pts[i].map((x,k)=>x+r*(a[k]*Math.cos(t)+b[k]*Math.sin(t)));
  });
  for(const i of [0,pts.length-1]){
   const [a,b]=rows[i],m=meshes.at(-1),k=m.pos.length;
   m.pos.push(pts[i].map(x=>x/1000));m.norm.push(cross(a,b).map(x=>i?x:-x));m.uv.push([.5,.5]);
   for(let j=0;j<24;j++){const q=i*25+j;m.ind.push(k,i?q:q+1,i?q+1:q);}
  }
 }
 function bend(name,pts){
  const path=[pts[0]];
  for(let i=1;i<pts.length-1;i++){
   const p=pts[i],near=q=>mix(p,q,Math.min(.48,45/Math.hypot(...sub(q,p))));
   const a=near(pts[i-1]),b=near(pts[i+1]);
   path.push(...range(10,t=>mix(mix(a,p,t),mix(p,b,t),t)));
  }
  tube(name,[...path,pts.at(-1)]);
 }
 const Y=H-73,rail=x=>[x,Y,backZ(x,Y)-20];
 const half=s=>arms?[[s*254,6,194],[s*250,447,151],[s*250,585,136],[s*252,Y,49],[s*257,Y,-172],rail(s*207)]:
 [[s*(W-11),6,-D+11],[s*207,445,-196],[s*183,625,-189],rail(s*179)];
 bend('Continuous back frame',[...half(-1),rail(-115),rail(0),rail(115),...half(1).reverse()]);
 for(const s of [-1,1]){
  const x=s*110,z=backZ(x,Y);
  tube('Fastener '+s,[[x,Y,z-24],[x,Y,z+1.5]],7);
  tube('Spacer '+s,[[x,Y,z-20],[x,Y,z-7]],18);
  const foot=arms?[s*(W-11),6,-D+11]:[s*204,6,211];
  bend('Seat support '+s,[foot,[s*177,450,arms?-169:166],[s*123,450,arms?-128:124],[s*123,450,arms?122:-121],arms?[s*250,447,151]:[s*207,445,-196]]);
  for(const [x,,z] of [foot,half(s)[0]])tube('Glide '+x,[[x,0,z],[x,8,z]],11,2);
  tube('Tie '+s,[[-126,441,s*80],[126,441,s*80]],8,2);
 }
 const pts=meshes.flatMap(m=>m.pos);
 for(const [i,size] of def.dimensions_m.entries()){
  const vals=pts.map(p=>p[i]);
  assert(Math.abs(Math.max(...vals)-Math.min(...vals)-size)<.00001,JSON.stringify([i,Math.min(...vals),Math.max(...vals)]));
 }
 assert(meshes[0].pos.some(([x,y,z])=>x===0&&y===.46&&z=== (D-205)/1000));
 const textures=[grain(arms)];
 const glb=encodeGlb(def,meshes,materials,textures);
 def.sha256=createHash('sha256').update(glb).digest('hex');
 save(def.file,glb);
 save('source/'+id+'.json',JSON.stringify(def,null,2));
 if(!arms){
  materials[1]={name:'Chrome',pbrMetallicRoughness:{baseColorFactor:[.79,.81,.84,1],roughnessFactor:.15,metallicFactor:1}};
  save('materials/'+id+'-chrome.json',JSON.stringify({model:id,id:'chrome',materials,assignments:Object.fromEntries(meshes.map(m=>[m.name,m.material]))},null,2));
  save('../../../Saved/oak-chrome.glb',encodeGlb(def,meshes,materials,textures));
 }
 console.log(id,def.dimensions_m);
}
