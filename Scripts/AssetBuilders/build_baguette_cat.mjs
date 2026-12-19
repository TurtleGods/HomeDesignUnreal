import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
const root=new URL('../../SourceAssets/pending/lounge/',import.meta.url);
const id='baguette-cat-plush-25',meshes=[];
const {sin,cos,PI,hypot,sqrt}=Math;
const unit=a=>a.map(x=>x/hypot(...a)),sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([a,b,c],[x,y,z])=>[b*z-c*y,c*x-a*z,a*y-b*x];
const palette=[['Crust',[255,255,255]],['Black plush',[14,13,19]],['White paws',[250,249,247]],['Pads',[232,140,153]],['Muzzle',[255,223,219]],['Mouth',[167,32,44]],['Yellow thread',[252,215,58]]];
const materials=palette.map(([name,c],i)=>({name,doubleSided:true,pbrMetallicRoughness:{baseColorFactor:[...c.map(v=>(v/255)**2.2),1],metallicFactor:0,roughnessFactor:.9,...(i?{}:{baseColorTexture:{index:0}})},...(i?{}:{normalTexture:{index:1,scale:.42}})}));
const N=512,rgb=Buffer.alloc(N*N*3),normal=Buffer.alloc(rgb.length);
let seed=233;
const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296-.5);
for(let j=0;j<N;j++)for(let i=0;i<N;i++){
 const a=i/N*2*PI,t=1-j/N,x=-sin(a),shade=Math.min(1,Math.abs(cos(a))**3*1.6)*Math.min(1,t*7,(1-t)*8);
 const grain=rand()*20+2*sin(j*.27+cos(i*.07));
 const score=cos(a)<0&&[.23,.51,.78].some(k=>Math.abs((t-k-.078*x)/.084)**1.55+Math.abs(x/.714)**2.45<1);
 const p=3*(i+j*N);
 for(let c=0;c<3;c++)rgb[p+c]=Math.min(255,(score?[255,227,159][c]:[239,182,94][c]-shade*[80,106,52][c])+grain);
 normal[p]=128+rand()*68;normal[p+1]=128+rand()*68;normal[p+2]=250;
}
function grid(name,material,n,m,fn,wrap=false){
 const pos=[],norm=[],uv=[],ind=[];
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const p=fn(i/n,j/m);pos.push(p);uv.push([i/n*5,2.4*(1-j/m)]);
 }
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const k=j*(n+1)+i,l=k+n+1;
  const dx=sub(pos[i===n&&wrap?k-n+1:k+(i<n)],pos[i===0&&wrap?k+n-1:k-(i>0)]);
  const dy=sub(pos[k+(j<m)*(n+1)],pos[k-(j>0)*(n+1)]);
  norm.push(unit(cross(dx,dy)));
  if(i<n&&j<m)ind.push(k,k+1,l,l,k+1,l+1);
 }
 meshes.push({name,material,pos,norm,uv,ind});
}
function oval(name,mat,x,y,z,w,h,d,tilt=0){
 grid(name,mat,24,12,(u,v)=>{
  const t=u*2*PI,a=(v-.5)*(PI-.006),b=h*sin(a);
  return [x+w*cos(a)*sin(t)+tilt*b,y+b,z+d*cos(a)*cos(t)];
 },true);
}
grid('Baguette',0,112,88,(u,v)=>{
 const a=u*2*PI,r=Math.max(.001,1-Math.abs(2*v-1)**5)**.38;
 const pleat=1-.012*Math.exp(-((cos(a)*22)**2))+.004*sin(v*58+a*3);
 return [40*r*sin(a)*pleat,14+236*v,36*r*cos(a)*pleat];
},true);
meshes[0].uv=meshes[0].pos.map((p,i)=>[(i%113)/112,1-Math.floor(i/113)/88]);
oval('Lip',2,0,122,35,15,8,2.5);
oval('Smile',5,0,122,37,13,6,2);
for(const s of [-1,1]){
 oval('Leg',1,12*s,15,19,7,8,23);
 oval('Slipper',2,13*s,10,37,10,10,9);
 oval('Pad',3,13*s,7,45.3,4.7,2.6,1);
 for(let i=0;i<4;i++)oval('Toe',3,13*s+(i-1.5)*3.55,14-Math.abs(i-1.5)*1.5,45.4-Math.abs(i-1.5),1.4,2.1,1.1);
 grid('Sleeve',1,24,20,(u,v)=>{
  const t=sin((v-.5)*3.13),r=6.6*(1-t*t)**.24;
  return [s*(35-4*t)+r*sin(u*2*PI),88+20*t,28-10*t+r*cos(u*2*PI)];
 },true);
 oval('Mitten',2,s*39,65,39,7,11,7,-s*.16);
 oval('Pink palm',3,s*33.3,64,41,1.6,4,3);
 const x=10*s;
 for(const [mat,r,z] of [[2,6.6,34],[1,5.9,35],[2,4.8,35.6]])
  oval('Eye',mat,x,147,z,r,r,1.7);
 oval('Lid',1,x,147,37.1,5.5,2.9,1);
 for(const side of [-1,1])oval('Iris',6,x+side*3.22,147,37.95,.86,1.38,.35);
 oval('Cheek',4,s*5.6,129,39,9.6,8,8);
 for(const h of [0,2.4])grid('Whisker',1,14,4,(u,v)=>{
  const x=5.5+7*(s>0?u:1-u),y=128+h-(s>0?u:1-u);
  return [s*x,y+(v-.5)*.9,39.35+8*sqrt(1-((x-5.6)/9.6)**2-((y-129)/8)**2)];
 },false);
}
oval('Stitch',1,0,130,45.6,.62,5,.66);
oval('Nose',1,0,135,45,3.7,2.7,2);
const all=meshes.flatMap(m=>m.pos);
const bounds=[0,1,2].map(i=>{const a=all.map(p=>p[i]);return [Math.min(...a),Math.max(...a)]});
const size=[80,250,80],scale=bounds.map(([lo,hi],i)=>size[i]/(hi-lo));
for(const m of meshes){
 m.pos=m.pos.map(p=>p.map((x,i)=>((x-bounds[i][0])*scale[i]-(i===1?0:size[i]/2))/1000));
 m.norm=m.norm.map(p=>unit(p.map((v,i)=>v/scale[i])));
 assert(m.norm.flat().every(Number.isFinite));
}
const def={id,name:'法棍小貓絨毛娃娃',file:'models/'+id+'.glb',dimensions_m:[.08,.25,.08],properties:{type:'object',can_sit:false,rests_on_surfaces:true},accuracy:'visual approximation',reference:'Seven user photos. Seated pose including paws.',construction:{pose:"seated",static:true}};
const glb=encodeGlb(def,meshes,materials,[png(N,N,rgb),png(N,N,normal)]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const path=new URL(file,root);
 if(process.argv.includes('--check'))assert(fs.readFileSync(path).equals(data));
 else fs.writeFileSync(path,data);
}
console.log(bounds,glb.length);
