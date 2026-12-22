import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
const sub=(a,b)=>a.map((x,i)=>x-b[i]),unit=a=>a.map(x=>x/Math.hypot(...a));
const cross=([a,b,c],[d,e,f])=>[b*f-c*e,c*d-a*f,a*e-b*d];
import {turn} from './pendant_lathe.mjs';
const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
function grain(){
 const rgb=Buffer.alloc(512*512*3);
 let seed=421;
 const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296-.5);
 const bands=Array.from({length:512},rand);
 for(let y=0;y<512;y++)for(let x=0;x<512;x++){
  const t=x+3*Math.sin(.013*y+.034*x)+.012*y;
  const l=1+.037*Math.sin(.31*t+Math.sin(t*.1))+.13*bands[Math.floor(t+512)%512]+.065*rand()+.03*Math.sin(2*t);
  [226,199,167].forEach((c,k)=>rgb[(512*y+x)*3+k]=c*l);
 }
 return png(512,512,rgb);
}
function grid(name,mat,n,m,fn,flip=false){
 const mesh={name,material:mat,pos:[],norm:[],uv:[],ind:[]};
 const {pos,norm,uv,ind}=mesh;
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const p=fn(i/n,j/m);pos.push(p.map(v=>v/1000));
  uv.push([i/n,j/m]);
 }
 for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
  const k=j*(n+1)+i,l=k+n+1;
  const dx=sub(pos[k+(i<n)],pos[k-(i>0)]),dy=sub(pos[k+(j<m)*(n+1)],pos[k-(j>0)*(n+1)]);
  norm.push(unit(flip?cross(dy,dx):cross(dx,dy)));
  if(i<n&&j<m)ind.push(...(flip?[k,l,k+1,l,l+1,k+1]:[k,k+1,l,l,k+1,l+1]));
 }
 meshes.push(mesh);
}

const meshes=[],id='bentwood-lounge-chair-59';
const def={id,name:'淺橡木曲木休閒椅 59 cm',file:'models/'+id+'.glb',dimensions_m:[.59,.74,.57],
 properties:{type:'chair',can_sit:true,seat_count:1,seat_height_ratio:38/74,seat_back_ratio:-17.5/57,
   seat_width_ratio:1,seat_depth_ratio:46/57},
 accuracy:'visual approximation',reference:'User photos and dimensions. Estimated veneer, shell thickness and bend profiles.',
 construction:{seat_width_mm:590,seat_depth_mm:460,seat_height_mm:380,shell_thickness_mm:10,armrests:false}};
const materials=[
 {name:'Natural oak',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.42}},
 {name:'Plywood edge',pbrMetallicRoughness:{baseColorTexture:{index:0},baseColorFactor:[.81,.74,.66,1],metallicFactor:0,roughnessFactor:.5}},
 {name:'Graphite hardware',pbrMetallicRoughness:{baseColorFactor:[.055,.05,.046,1],metallicFactor:.54,roughnessFactor:.38}}
];

// Map a square to a softly squared oval. The front of the seat rolls down.
for(const back of [false,true]){
 const label=back?'Back':'Seat';
 function shell(u,v,h){
   const a=2*u-1,b=2*v-1,k=back ? .42 : .35;
   const x=a*Math.sqrt(1-k*b*b),y=b*Math.sqrt(1-k*a*a);
   if(back)return [277*x,570+170*y,-224-51*y+64*x*x+h];
   return [295*x,380+33*x*x-17*y*y+5*y+h,55-230*y];
 }
 for(const reverse of [false,true]){
   grid(label+(reverse?' underside':' face'),0,64,56,(u,v)=>shell(u,v,reverse?-10:0),reverse);
   const m=meshes.at(-1);
   m.uv=m.pos.map(([x,y,z])=>[.5+x/.61,back?(y-.31)/.53:(z+.21)/.52]);
 }
 const edges=[t=>[t,0],t=>[1,t],t=>[1-t,1],t=>[0,1-t]];
 edges.forEach((edge,i)=>grid(label+' ply '+i,1,i%2?56:64,1,(u,v)=>shell(...edge(u),-10*v),true));
}

// Cubic centre lines in the side elevation, ordered from foot to shell.
function curve(path,t){
 const i=Math.min(path.length-1,Math.floor(t*path.length)),v=t*path.length-i,u=1-v;
 const [a,b,c,d]=path[i];
 return a.map((x,k)=>x*u**3+3*b[k]*v*u*u+3*c[k]*u*v*v+d[k]*v**3);
}
function strip(name,side,path,width,depth){
 const count=path.length*28;
 function point(t,a,b){
   const [x,y,z]=curve(path,t);
   const [,dy,dz]=sub(curve(path,Math.min(1,t+.0001)),curve(path,Math.max(0,t-.0001)));
   const h=b*depth/2/Math.hypot(dy,dz);
   return [side*x+a*width/2,y-dz*h,z+dy*h];
 }
 // A rounded rectangular section keeps the laminated edges visible.
 const rim=[];
 for(let k=0;k<4;k++)for(let j=0;j<=4;j++){
   const angle=(k+j/4)*Math.PI/2;
   rim.push([(k===0||k===3 ? .84 : -.84)+.16*Math.cos(angle),(k<2?.68:-.68)+.32*Math.sin(angle)]);
 }
 const n=rim.length;
 grid(name,0,n,count,(u,v)=>point(v,...rim[Math.round(u*n)%n]),true);
 const m=meshes.at(-1);
 m.uv=m.uv.map(([u,v])=>[.1+u*.24,v]);
 for(const t of [0,1]){
   const cap={name:name+' end '+t,material:1,pos:[],uv:[],norm:[],ind:[]};
   const p=rim.map(([a,b])=>point(t,a,b).map(x=>x/1000));
   const normal=unit(cross(sub(p[5],p[0]),sub(p[10],p[0]))).map(x=>t?-x:x);
   cap.pos=p;cap.norm=p.map(()=>normal);cap.uv=rim.map(([a,b])=>[a*.04,b*.02]);
   for(let j=1;j<n-1;j++)cap.ind.push(...(t?[0,j+1,j]:[0,j,j+1]));
   meshes.push(cap);
 }
}
for(const side of [-1,1]){
 const tag=side<0?'Left ':'Right ';
 strip(tag+'front leg and rail',side,[
   [[241,5,205],[224,108,188],[205,222,170],[190,316,155]],
   [[190,316,155],[185,350,150],[181,373,130],[178,373,90]],
   [[178,373,90],[172,373,20],[159,375,-90],[155,367,-132]],
   [[155,367,-132],[152,359,-148],[152,318,-149],[152,265,-170]]
 ],48,19);
 strip(tag+'rear leg and back support',side,[
   [[175,5,-270],[167,117,-232],[154,260,-172],[152,332,-170]],
   [[152,332,-170],[150,411,-168],[151,469,-194],[152,544,-215]]
 ],45,20);
 for(const [x,z] of [[241,205],[175,-270]]){
   turn(meshes,tag+'pad',2,[[0,0],[7,0],[8,1],[8,7],[0,7]],24);
   for(const p of meshes.at(-1).pos){p[0]+=side*x/1000;p[2]+=z/1000;}
 }
 for(const [y,z] of [[283,-154],[321,-144]]){
   turn(meshes,tag+'fastener',2,[[0,-16],[5,-16],[5,2],[4,3],[0,3]],24);
   const m=meshes.at(-1);
   m.pos=m.pos.map(([a,b,c])=>[side*.152+a,y/1000-c,z/1000+b]);
   m.norm=m.norm.map(([a,b,c])=>[a,-c,b]);
 }
}
for(const m of meshes){
  assert(m.norm.flat().every(Number.isFinite),m.name);
  for(let i=0;i<m.ind.length;i+=3){
    const [a,b,c]=m.ind.slice(i,i+3).map(j=>m.pos[j]);
    const face=cross(sub(b,a),sub(c,a));
    assert(Math.hypot(...face)>1e-13,m.name);
  }
}
const points=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((size,k)=>{
  const values=points.map(p=>p[k]),lo=k===1?0:-size/2;
  assert(Math.abs(Math.min(...values)-lo)<1e-7 && Math.abs(Math.max(...values)-lo-size)<1e-7);
});
const glb=encodeGlb(def,meshes,materials,[grain()],['Light oak veneer']);
def.sha256=createHash('sha256').update(glb).digest('hex');
const catalog=JSON.parse(fs.readFileSync(new URL('catalog.json',root),'utf8'));
const index=catalog.models.findIndex(m=>m.id===id);
catalog.models[index<0?catalog.models.length:index]=def;
const json=obj=>Buffer.from(JSON.stringify(obj,null,2)+'\n');
for(const [path,data] of [[def.file,glb],['source/'+id+'.json',json(def)],['catalog.json',json(catalog)]]){
  const file=new URL(path,root);
  if(process.argv.includes('--check'))assert(fs.readFileSync(file).equals(data),path);
  else fs.writeFileSync(file,data);
}
console.log(def.name,def.dimensions_m,glb.length);
