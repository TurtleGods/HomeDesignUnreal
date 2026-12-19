import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
const root=new URL('../../SourceAssets/pending/lounge/',import.meta.url);
const id='rice-boy-plush-13',meshes=[];
const {sin,cos,PI,hypot,sqrt}=Math;
const unit=a=>a.map(x=>x/hypot(...a)),sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([a,b,c],[x,y,z])=>[b*z-c*y,c*x-a*z,a*y-b*x];
const palette=[['Loop fleece',[255,254,249]],['Nori velvet',[16,15,21]],['Grey velour',[161,166,163]],['Stitch border',[104,100,89]],['Black thread',[13,11,15]],['Satin white',[240,235,223]],['Blue thread',[28,59,141]],['Red pompom',[216,52,54]]];
const materials=palette.map(([name,c],i)=>({name,doubleSided:true,pbrMetallicRoughness:{baseColorFactor:[...c.map(v=>(v/255)**2.2),1],metallicFactor:0,roughnessFactor:i===3?.55:.94,...(i===0?{baseColorTexture:{index:0}}:{})},...(i===0?{normalTexture:{index:1,scale:.72}}:{})}));
// Small overlapping curls, wrapped across the texture boundaries.
const N=512,H=new Float32Array(N*N),rgb=Buffer.alloc(N*N*3),normal=Buffer.alloc(rgb.length);
let seed=126;
const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296);
const idx=(x,y)=>(x&511)+N*(y&511);
for(let k=0;k<3400;k++){
 const x=N*rand(),y=N*rand(),r=2+rand()*4,a=rand()*6.28,b=.6+rand()*.5;
 for(let j=-9;j<=9;j++)for(let i=-9;i<=9;i++){
  const d=(hypot(i,j)-r-.85*sin(2*Math.atan2(j,i)+a))/2;
  const n=idx(Math.floor(x)+i,Math.floor(y)+j);
  H[n]=Math.max(H[n],b*Math.exp(-d*d));
 }
}
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
 const i=idx(x,y),c=201+42*H[i]+11*rand();
 rgb.fill(c,i*3,i*3+3);
 const v=unit([H[idx(x-1,y)]-H[idx(x+1,y)],H[idx(x,y+1)]-H[idx(x,y-1)],1.2]);
 v.forEach((a,k)=>normal[i*3+k]=128+127*a);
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
 grid(name,mat,32,16,(u,v)=>{
  const t=u*2*PI,a=(v-.5)*(PI-.006),b=h*sin(a);
  return [x+w*cos(a)*sin(t)+tilt*b,y+b,z+d*cos(a)*cos(t)];
 },true);
}
// Horizontal sections in mm: elevation, half-width and half-depth.
const rows=[[11,.1,.1],[11.4,27,12],[13,43,19],[19,56,25],[29,63,28],[42,65,29.5],[55,63,30],[71,57,29],[87,48,26],[101,36,22],[112,23,16],[118,12,9],[120,.1,.1]];
function profile(t){
 const i=Math.min(rows.length-2,Math.floor(t)),v=t-i;
 return rows[i].map((b,k)=>{
  const a=rows[Math.max(0,i-1)][k],c=rows[i+1][k],d=rows[Math.min(i+2,rows.length-1)][k];
  return b+.5*v*(c-a+v*(2*a-5*b+4*c-d+v*(3*(b-c)+d-a)));
 });
}
const shape=a=>Math.sign(a)*Math.abs(a)**.74;
grid('Rounded triangle',0,144,96,(u,v)=>{
 const [y,w,d]=profile(v*12),a=2*PI*u;
 const fuzz=.23*sin(55*a+v*89)*sin(227*v-17*a)*sin(PI*v);
 return [(w+fuzz)*shape(sin(a)),y,(d+fuzz)*shape(cos(a))];
},true);
function face(x,y){
 let a=0,b=12;
 for(let i=0;i<18;i++){const t=(a+b)/2;if(profile(t)[0]<y)a=t;else b=t;}
 const [,w,d]=profile(b);
 return d*Math.max(0,1-Math.abs(x/w)**(2/.74))**.37;
}
grid('Seaweed wrap',1,48,64,(u,v)=>{
 const x=56*(u-.5),q=v*2-1;
 const y=11.5+(q<0?8:34)*q*q;
 return [x,y-.75,Math.sign(q)*(face(x,y)+.7)*Math.min(1,Math.abs(q)*12)];
});
for(const s of [-1,1]){
 oval('Foot '+s,2,5.5*s,9,12,5.5,9,9);
 oval('Toe '+s,2,5.5*s,5.8,18,5.6,5.75,7);
 grid('Arm '+s,2,32,32,(u,v)=>{
  const a=u*PI*2,t=(v-.5)*(PI-.004),q=sin(t),r=7.4*cos(t)**.55;
  return [s*(46-3*q+2*cos(t))+r*sin(a),32+18*q,29-8*q+r*cos(a)];
 },true);
 const x=16*s;
 for(const [mat,w,h,z] of [[3,13.3,6.3,.55],[2,12.1,5.3,1],[4,9.6,4.3,1.5],[5,7.9,3.1,1.9],[6,5.1,2.65,2.2],[4,3.3,1.45,2.45]]){
  grid('Embroidery '+s+' '+mat,mat,40,6,(u,v)=>{
   const t=(2*u-1)*.9999,X=x+w*t,l=sqrt(1-t*t);
   const y=53+1.1*s*t+(mat===2||mat===3?h*l*(2*v-1):1.1-h*l*(1-v));
   return [X,y,face(X,y)+z];
  });
 }
 grid('Eyelid '+s,4,32,2,(u,v)=>{const X=x+20*(u-.5),Y=54.1+2.2*s*(u-.5)+1.3*(v-.5);return [X,Y,face(X,Y)+2.8]});
}
// Cone directed out from the face, tapering into the red tip.
grid('Muzzle',2,48,24,(u,v)=>{
 const a=u*2*PI,r=10-5*v;
 return [-r*sin(a),36-4*v+r*cos(a),27+24*v];
},true);
for(const s of [-1,1])grid('Stitched line '+s,4,10,16,(u,v)=>{
 const t=.32+.65*v,a=2*PI*u,r=10-5*t;
 return [s*r*.42-.54*sin(a),36-4*t+r*.906+.54*cos(a),27+24*t];
},true);
oval('Pom pom',7,0,32,53,6.8,6.8,6.8);
const all=meshes.flatMap(m=>m.pos);
const bounds=[0,1,2].map(i=>{const a=all.map(p=>p[i]);return [Math.min(...a),Math.max(...a)]});
const size=[130,120,90],scale=bounds.map(([lo,hi],i)=>size[i]/(hi-lo));
for(const m of meshes){
 m.pos=m.pos.map(p=>p.map((x,i)=>((x-bounds[i][0])*scale[i]-(i===1?0:size[i]/2))/1000));
 m.norm=m.norm.map(p=>unit(p.map((v,i)=>v/scale[i])));
 assert(m.norm.flat().every(Number.isFinite));
}
const def={id,name:'飯糰男孩絨毛娃娃',file:'models/'+id+'.glb',dimensions_m:[.13,.12,.09],properties:{type:'object',can_sit:false,rests_on_surfaces:true},accuracy:'visual approximation',reference:'Five user photographs. 60 mm padded body plus protruding nose.',construction:{body_depth_m:.06,static:true}};
const glb=encodeGlb(def,meshes,materials,[png(N,N,rgb),png(N,N,normal)]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const path=new URL(file,root);
 if(process.argv.includes('--check'))assert(fs.readFileSync(path).equals(data));
 else fs.writeFileSync(path,data);
}
console.log(bounds,glb.length);
