import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const root=new URL('../../SourceAssets/pending/lounge/',import.meta.url);
const id='rabbit-plywood-chair-245',meshes=[];
const def={id,name:'淺木兔耳椅 24.5 cm',file:'models/'+id+'.glb',dimensions_m:[.245,.552,.28],
 properties:{type:'chair',can_sit:true,seat_height_ratio:287/552,seat_back_ratio:-.17,seat_width_ratio:158/245,seat_depth_ratio:174/280},
 accuracy:'visual approximation',reference:'User photo, dimension drawing and wood closeup',
 construction:{seat_height_m:.287,plywood_mm:11,texture:'rabbit-wood.png'}};
const tex=fs.readFileSync(new URL('source/rabbit-wood.png',root));
assert(tex.readUInt32BE(16)===715&&tex.readUInt32BE(20)===796);
const mats=['Wood veneer','Plywood edge','Chrome'].map((name,i)=>({name,pbrMetallicRoughness:i===2?
 {baseColorFactor:[.78,.8,.84,1],metallicFactor:1,roughnessFactor:.16}:
 {baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.39}}));
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
function grid(name,material,n,m,fn,flip){
 const mesh={name,material,pos:[],norm:[],uv:[],ind:[]}, {pos,norm,uv,ind}=mesh;
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const [x,y,z,u,v]=fn(i/n,j/m);
  pos.push([x/1000,y/1000,z/1000]);norm.push([0,0,0]);uv.push([u/715,v/796]);
  const k=j*(n+1)+i,l=k+n+1;
  if(i<n&&j<m)ind.push(...(flip?[k,l,k+1,l,l+1,k+1]:[k,k+1,l,l,k+1,l+1]));
 }
 for(let i=0;i<ind.length;i+=3){
  const ids=ind.slice(i,i+3),[a,b,c]=ids.map(k=>pos[k]),[x,y,z]=sub(b,a),[u,v,w]=sub(c,a);
  const q=[y*w-z*v,z*u-x*w,x*v-y*u];
  for(const k of ids)q.forEach((f,h)=>norm[k][h]+=f);
 }
 mesh.norm=norm.map(a=>a.map(v=>v/Math.hypot(...a)));
 assert(mesh.norm.flat().every(Number.isFinite));
 meshes.push(mesh);
}
// Each half runs from the seat nose through the bend to one rounded ear.
const A=1.33,R=32,Y=287+R*(1-Math.cos(A)),Z=-34-R*Math.sin(A);
for(const s of [-1,1]){
 function shell(u,j,h){
  let x,y,z;
  if(j<=16){
   x=81*u;y=287-11*h;
   z=-34+(1-j/16)*(102+72*Math.sqrt(1-u*u));
  }else if(j<=36){
   const a=A*(j-16)/20;
   x=81*u;y=287+R-(R+11*h)*Math.cos(a);z=-34-(R+11*h)*Math.sin(a);
  }else{
   const v=(j-36)/64,t=1-(1-v)**2;
   const inner=11*Math.sqrt(Math.min(1,t/.11)*(2-Math.min(1,t/.11)))+12*t+9*t*t;
   const shift=s>0?6*t:-6*t;
   x=inner+(81+20*t+shift-inner)*u;
   y=Y+(552-Y)*v-35*(1-Math.sqrt(Math.max(0,1-(2*u-1)**2)))*v**5;
   z=Z-(y-Y)*.245-11*h;
  }
  // Sample clear veneer on either side of the opening, avoiding the white background.
  return [x*s,y,z,350+s*x*1.56+(s<0?-70:141)*Math.min(1,Math.max(0,(y-312)/42)),439-(y-287)*1.52+(z+34)*.24];
 }
 const at=(u,v,h)=>shell(u,Math.round(v*100),h);
 for(const h of [0,1])grid('Shell '+s+' '+h,0,48,100,(u,v)=>at(u,v,h),s<0?!h:!!h);
 const edges=[t=>[t,0],t=>[1,t],t=>[1-t,1],t=>[0,1-.64*t]];
 edges.forEach((edge,i)=>grid('Ply '+s+' '+i,1,[48,100,48,64][i],1,(t,h)=>{
  const [x,y,z]=at(...edge(t),h);
  return [x,y,z,260+186*t,683+46*h];
 },s>0));
}
for(const s of [-1,1])for(const f of [-1,1]){
 turn(meshes,'Leg '+s+' '+f,2,[[0,0],[5,0],[5,270],[6,273],[9,274],[9,276],[0,276]],40);
 const m=meshes.at(-1),dx=s*(54-117.5)/276,dz=(f>0?68-116:-30+135)/276;
 m.pos=m.pos.map(([x,y,z])=>[x+.1175*s+y*dx,y,z+(f>0?.116:-.135)+y*dz]);
 m.norm=m.norm.map(([x,y,z])=>{const v=y-x*dx-z*dz,l=Math.hypot(x,v,z);return [x/l,v/l,z/l]});
}
const all=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((v,i)=>{
 const p=all.map(a=>a[i]);console.log(Math.min(...p),Math.max(...p));assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<1e-6);
});
assert(meshes[0].pos[0][1]===.287);
const glb=encodeGlb(def,meshes,mats,[tex]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const url=new URL(file,root);
 if(process.argv.includes('--check'))assert(fs.readFileSync(url).equals(data));
 else fs.writeFileSync(url,data);
}
