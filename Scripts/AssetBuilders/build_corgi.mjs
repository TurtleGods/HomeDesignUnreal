// Adult Pembroke Welsh Corgi in a seated pose. Metres; Y up, front +Z.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..');
const pack=path.join(root,'SourceAssets/model-packs/lounge'),check=process.argv.includes('--check');
const materials=[
 ['Red sable coat',[.49,.235,.07],.91],['Ivory white coat',[.89,.865,.79],.95],
 ['Warm ear interior',[.36,.19,.145],.93],['Nose and lip leather',[.017,.012,.009],.39],
 ['Dark brown eyes',[.027,.012,.006],.12],['Eye catchlights',[.95,.95,.93],.1],
 ['Mouth interior',[.06,.015,.012],.8],['Tongue',[.55,.19,.22],.63],
].map(([name,color,roughnessFactor])=>({name,pbrMetallicRoughness:{baseColorFactor:[...color,1],roughnessFactor,metallicFactor:0}}));
const meshes=[];
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
function surface(name,rings,material){
 const pos=rings.flat(),n=rings[0].length,ind=[];
 for(let j=0;j<rings.length-1;j++)for(let i=0;i<n;i++){
  const a=j*n+i,b=j*n+(i+1)%n,c=a+n,d=b+n;
  // Ring order is counterclockwise from above, with outward winding.
  for(const f of [[a,c,b],[b,c,d]]){
   const normal=cross(sub(pos[f[1]],pos[f[0]]),sub(pos[f[2]],pos[f[0]]));
   if(Math.hypot(...normal)>1e-12)ind.push(...f);
  }
 }
 const normals=pos.map(()=>[0,0,0]);
 for(let i=0;i<ind.length;i+=3){const f=ind.slice(i,i+3),nor=cross(sub(pos[f[1]],pos[f[0]]),sub(pos[f[2]],pos[f[0]]));
  for(const k of f)for(let axis=0;axis<3;axis++)normals[k][axis]+=nor[axis];}
 const norm=normals.map(v=>{const l=Math.hypot(...v)||1;return v.map(x=>x/l);});
 const uv=pos.map((_,i)=>[(i%n)/n,Math.floor(i/n)/(rings.length-1)]);
 const groups=new Map();
 for(let i=0;i<ind.length;i+=3){const f=ind.slice(i,i+3),p=[0,1,2].map(k=>f.reduce((s,v)=>s+pos[v][k]/3,0));
  const mat=typeof material==='function'?material(p):material;
  if(!groups.has(mat))groups.set(mat,[]);groups.get(mat).push(...f);}
 for(const [mat,faces] of groups)meshes.push({name:name+' '+materials[mat].name,material:mat,pos,norm,uv,ind:faces});
}
function ellipsoid(name,c,r,material,tilt=0){
 const rings=[];
 for(let j=0;j<=24;j++){
  const a=Math.PI*j/24,ring=[];
  for(let i=0;i<40;i++){
   const t=i/40*Math.PI*2;
   const x=r[0]*Math.sin(a)*Math.cos(t),y=-r[1]*Math.cos(a),z=r[2]*Math.sin(a)*Math.sin(t);
   ring.push([c[0]+x,c[1]+y*Math.cos(tilt)-z*Math.sin(tilt),c[2]+y*Math.sin(tilt)+z*Math.cos(tilt)]);
  }rings.push(ring);
 }surface(name,rings,material);
}
import {png} from './furniture_assets.mjs';
// Smooth implicit anatomy in cm. Surface nets share a vertex per crossing cell.
const shapes=[];
function mass(x,y,z,w,h,d,blend=1.5,lean=0,spread=0){shapes.push({x,y,z,w,h,d,blend,lean,spread});}
mass(0,12,-9,10.3,11.9,13);
mass(0,18,0,9.6,10,14,3,.65);
mass(0,24,6,8.4,10,8,3,.32);
mass(0,32.2,9,8.35,7.25,7.4,2);
mass(0,30.9,15,4.35,3.4,5.7,1.5);
mass(0,30.4,19,3.6,2.45,3.6,1);
mass(0,28.5,16,3.4,1.75,5,.65);
mass(0,9,-21,3,3,4,1.6);
for(const s of [-1,1]){
 mass(s*8.6,8,-7,5.4,7.9,9.6,2.5,.36);
 mass(s*10,2.3,1,3.35,2.35,6.3,1);
 mass(s*5.3,14,6,3.6,7,4.1,2.6,-.18);
 mass(s*5.2,7.5,8.2,2.35,6.7,2.7,1.6,-.18);
 mass(s*5.2,2.1,10,2.8,2.1,4,.9);
 for(const dx of [-1.55,0,1.55])mass(s*5.2+dx,1.45,13.1,1.05,1.45,1.85,.45);
 mass(s*5.2,30,10,3.55,3.9,5,1.6);
 mass(s*2,30.2,19.6,2.15,2.15,2.85,.65);
 mass(s*7,38.1,7.6,3.55,5.7,1.72,1,-.12,s*.47);
 mass(s*9.3,42.2,7.1,1.8,2.8,1.12,.85,-.08,s*.28);
}
const step=.36,N=92,H=132,D=142,L=N*H;
const field=new Float32Array(L*D).fill(100);
const xyz=(i,j,k)=>[i*step-16,j*step-1,k*step-26];
for(const {x,y,z,w,h,d,blend:b,lean,spread} of shapes){
 for(let j=0;j<H;j++){
  const Y=j*step-1-y;
  if(Math.abs(Y)>h+5)continue;
  for(let k=0;k<D;k++){
   const Z=k*step-26-z-Y*lean;
   if(Math.abs(Z)>d+5)continue;
   for(let i=0;i<N;i++){
    const X=i*step-16-x-Y*spread;
    const a=i+j*N+k*L,r=(Math.sqrt((X/w)**2+(Y/h)**2+(Z/d)**2)-1)*Math.min(w,h,d);
    field[a]=Math.min(r,field[a])-Math.max(0,b-Math.abs(r-field[a]))**2/(4*b);
   }
  }
 }
}
const verts=[],faces=[],ids=new Int32Array(field.length).fill(-1),stride=[1,N,L];
for(let k=0;k<D-1;k++)for(let j=0;j<H-1;j++)for(let i=0;i<N-1;i++){
 const a=i+j*N+k*L,values=[0,1,N,N+1,L,L+1,L+N,L+N+1].map(o=>field[a+o]);
 if(values.every(v=>v>=0)||values.every(v=>v<0))continue;
 const p=[0,0,0];let count=0;
 for(let t=0;t<8;t++)for(let axis=0;axis<3;axis++){
  const bit=1<<axis;
  if(t&bit||(values[t]<0)===(values[t+bit]<0))continue;
  for(let q=0;q<3;q++)p[q]+=(t>>q)&1;
  p[axis]+=values[t]/(values[t]-values[t+bit]);count++;
 }
 ids[a]=verts.length;verts.push(xyz(i+p[0]/count,j+p[1]/count,k+p[2]/count));
 for(let q=0;q<3;q++){
  if((values[0]<0)===(values[1<<q]<0))continue;
  const u=stride[(q+1)%3],v=stride[(q+2)%3];
  const f=[ids[a],ids[a-u],ids[a-u-v],ids[a-v]];
  if(f.includes(-1))throw Error('open surface');
  if(values[0]>=0)f.reverse();
  faces.push([f[0],f[1],f[2]],[f[0],f[2],f[3]]);
 }
}
const normals=verts.map(()=>[0,0,0]);
for(const f of faces){
 const [a,b,c]=f.map(i=>verts[i]),n=cross(sub(b,a),sub(c,a));
 for(const i of f)for(let q=0;q<3;q++)normals[i][q]+=n[q];
}
const normalized=v=>v.map(x=>x/Math.hypot(...v));
const ns=normals.map(normalized);
let seed=38471;
function random(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296;}
const clamp=x=>Math.min(1,Math.max(0,x));
function coat([x,y,z]){
 const a=Math.abs(x),wave=.12*Math.sin(4*y+z)+.09*Math.cos(x*6+z);
 const blaze=1.05+.055*(y-34)+.17*Math.sin(y);
 const white=Math.min(Math.max(a-blaze,12-z,y-38.3),Math.max(y-32.2,16.4-z),
 Math.max(y-30.4,9-z),Math.max(29.3-y,y-30.8,12-z,a-5),
 Math.max(4.6+.19*(23-y)-z,y-28,8-y,a-6.6),Math.max(y-5.1,3-z),Math.max(y-3.7,1-z),
 Math.max(Math.abs(y-26.3+.16*z)-1.45,4-z));
 const mask=clamp(.5-(white+wave)*2.3);
 const shade=clamp((y-12)/15)*clamp((6-z)/9)*.22+.14*clamp((y-35)/5);
 let rgb=[192,109,47].map((v,i)=>v*(1-shade)*(1-mask)+[245,238,218][i]*mask);
 if(y>37&&z>8.35-.14*(y-38)&&Math.abs(a-7-.47*(y-38))<2.35-.23*(y-37))rgb=[155,93,74];
 if(z>12){
  const eye=Math.exp(-((a-4.1)**2/2.8+(y-33.6)**2/1.3));
  const brow=Math.exp(-((a-4.4)**2/3+(y-35.3)**2/.75));
  const lip=Math.exp(-((y-28.9-.14*(19-z))**2/.06))*clamp((z-15)/2);
  rgb=rgb.map(v=>v*(1-.8*eye-.84*lip)+brow*40);
 }
 return rgb;
}
// Each triangle has a padded patch with interpolated coat markings and fine streaks.
const tile=8,S=4096,atlas=Buffer.alloc(S*S*3);
let m;
for(let t=0;t<faces.length;t++){
 if(t%10000===0){m={name:'Sable and white double coat '+t,material:0,pos:[],norm:[],uv:[],ind:[]};meshes.push(m);}
 const f=faces[t],ox=t%512*tile,oy=Math.floor(t/512)*tile;
 if(oy>=S)throw Error('atlas full');
 const colors=f.map(i=>coat(verts[i]));
 for(let j=0;j<8;j++)for(let i=0;i<8;i++){
  let u=clamp((i-1)/5),v=clamp((j-1)/5);if(u+v>1){const d=u+v;u/=d;v/=d;}
  const noise=14*(random()-.5)+6*Math.sin(i*3+j*.6+t);
  for(let q=0;q<3;q++)atlas[((oy+j)*S+ox+i)*3+q]=Math.max(0,Math.min(255,colors[0][q]*(1-u-v)+colors[1][q]*u+colors[2][q]*v+noise));
 }
 f.forEach((id,j)=>{m.ind.push(m.pos.length);m.pos.push(verts[id].map(x=>x/100));m.norm.push(ns[id]);m.uv.push([(ox+1.5+(j===1?5:0))/S,(oy+1.5+(j===2?5:0))/S]);});
}
materials[0].pbrMetallicRoughness.baseColorFactor=[1,1,1,1];
materials[0].pbrMetallicRoughness.baseColorTexture={index:0};
// Tapered guard hairs follow the surface toward the chest and flanks.
for(let t=0;t<verts.length;t++){
 const p=verts[t],n=ns[t];
 if(p[1]<5||p[1]>35||p[2]>13||random()>.62)continue;
 const flow=[Math.sign(p[0])*.25,-1,-.55],dot=flow.reduce((s,v,i)=>s+v*n[i],0);
 const dir=normalized(flow.map((v,i)=>v-dot*n[i]+.38*n[i])),side=normalized(cross(n,dir));
 const len=.32+random()*.53,mat=coat(p)[1]>178?1:8;
 let h=meshes.find(a=>a.name==='Guard hairs '+mat);
 if(!h){h={name:'Guard hairs '+mat,material:mat,pos:[],norm:[],uv:[],ind:[]};meshes.push(h);}
 const k=h.pos.length;
 for(const s of [-1,1,0]){h.pos.push(p.map((v,i)=>(v+(s?s*.027*side[i]-.035*n[i]:len*dir[i]))/100));h.norm.push(n);h.uv.push([.5+s*.5,s?0:1]);}
 h.ind.push(k,k+2,k+1);
}
materials.push({name:'Sable guard hairs',doubleSided:true,pbrMetallicRoughness:{baseColorFactor:[.48,.155,.035,1],metallicFactor:0,roughnessFactor:.95}});
materials[1].doubleSided=true;
for(const s of [-1,1]){
 ellipsoid('Brown eye',[s*.041,.336,.152],[.010,.0083,.006],4);
 ellipsoid('Pupil',[s*.041,.336,.157],[.006,.006,.002],3);
 ellipsoid('Catchlight',[s*.039,.339,.159],[.0014,.0014,.0007],5);
 ellipsoid('Nostril',[s*.009,.32,.233],[.004,.0025,.0015],6);
}
ellipsoid('Black nose',[0,.32,.224],[.018,.012,.011],3);
ellipsoid('Lip line',[0,.289,.208],[.028,.0025,.009],3);
// Ground and centre without changing the measured adult-scale geometry.
const lo=[0,1,2].map(k=>Math.min(...meshes.map(m=>Math.min(...m.pos.map(p=>p[k])))));
const hi=[0,1,2].map(k=>Math.max(...meshes.map(m=>Math.max(...m.pos.map(p=>p[k])))));
const origin=[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2];
for(const m of meshes)m.pos=m.pos.map(p=>sub(p,origin));
const dimensions=hi.map((v,i)=>Number((v-lo[i]).toFixed(6)));
const def={id:'corgi-sitting-adult',name:'成犬柯基｜坐姿・原尺寸',dimensions_m:dimensions,properties:{type:'object',can_sit:false},accuracy:'anatomical visual approximation',reference:'Adult Pembroke Welsh Corgi, shoulder height standard 25.4–30.5 cm: https://www.pwcca.org/Official-AKC-Breed-Standard ; seated ear-tip height 45 cm is an authoring estimate, not the standing shoulder height.',construction:{pose:'sitting',scale:'life size adult',standing_shoulder_reference_m:.28,seated_ear_tip_height_m:.45,front:'+Z',origin:'bottom center',coat:'red and white',animation:false}};
const bytes=encodeGlb(def,meshes,materials,[png(S,S,atlas)]),file=`models/${def.id}.glb`;
function write(file,bytes){const dest=path.join(pack,file);if(check){if(!fs.readFileSync(dest).equals(bytes))throw Error('Outdated '+file);}else fs.writeFileSync(dest,bytes);}
write(file,bytes);write(`source/${def.id}.json`,Buffer.from(JSON.stringify(def,null,2)+'\n'));
const catalog=JSON.parse(fs.readFileSync(path.join(pack,'catalog.json'),'utf8'));
const entry={id:def.id,name:def.name,file,dimensions_m:dimensions,sha256:createHash('sha256').update(bytes).digest('hex'),properties:def.properties,accuracy:def.accuracy};
catalog.models=catalog.models.some(m=>m.id===def.id)?catalog.models.map(m=>m.id===def.id?entry:m):catalog.models.concat([entry]);
write('catalog.json',Buffer.from(JSON.stringify(catalog,null,2)+'\n'));
console.log(`${check?'Verified':'Built'} ${def.id}: ${dimensions.map(v=>v*100).join(' x ')} cm, ${meshes.reduce((s,m)=>s+m.ind.length/3,0)} triangles`);
