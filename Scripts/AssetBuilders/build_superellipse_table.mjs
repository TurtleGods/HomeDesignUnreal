import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';

const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
const id='white-superellipse-table-135';
const def={id,name:'白色弧邊鍍鉻餐桌 135 cm',file:'models/'+id+'.glb',dimensions_m:[1.35,.72,.90],
  properties:{type:'table',can_sit:false,support_surface_height_m:.72},
  accuracy:'visual approximation',reference:'Two product views and supplied dimensions. Edge profile and leg assembly estimated.',
  construction:{top_thickness_mm:22,exponent:2.65,rod_diameter_mm:10,rods_per_leg:3,foot_diameter_mm:40}};
const meshes=[];
const materials=[['霧白桌面',.88,0,.34],['鍍鉻桌腳',.76,1,.16]].map(([name,c,metallicFactor,roughnessFactor])=>
  ({name,pbrMetallicRoughness:{baseColorFactor:[c,c,c,1],metallicFactor,roughnessFactor}}));

// Form the shallow undercut and rolled rim, then map each ring to a superellipse.
turn(meshes,'White laminate',0,[[0,698],[431,698],[434,699],[448,708],[449.6,709.6],
  [450,711],[450,718.8],[449.65,719.65],[448.8,720],[0,720]],192);
const top=meshes[0],n=def.construction.exponent;
top.pos=top.pos.map(([x,y,z],i)=>{
  const r=Math.hypot(x,z),s=r? r/Math.pow(Math.abs(x)**n+Math.abs(z)**n,1/n):1;
  const X=x*s*1.5,Z=z*s;
  const [nx,ny,nz]=top.norm[i],h=Math.hypot(nx,nz);
  const a=x*Math.abs(x)**(n-2)/1.5,b=z*Math.abs(z)**(n-2),l=Math.hypot(a,b)||1;
  top.norm[i]=[h*a/l,ny,h*b/l];
  top.uv[i]=[X+.675,Z+.45];
  return [X,y,Z];
});

function metal(name,x,z,profile){
  turn(meshes,name,1,profile,32);
  const m=meshes.at(-1);
  for(const p of m.pos){p[0]+=x/1000;p[2]+=z/1000;}
  return m;
}
// The three struts meet at a round glide and fan out towards individual sockets.
for(const x of [-429,429])for(const z of [-254,254]){
  metal('Glide',x,z,[[0,0],[19,0],[20,1],[20,3],[19,4],[0,4]]);
  for(let k=0;k<3;k++){
    const angle=2*Math.PI*k/3+Math.atan2(z,x);
    const a=Math.cos(angle),b=Math.sin(angle);
    const rod=metal('Chrome strut',x,z,[[0,3],[5,3],[5,40],[5,60],[5,80],[5,100],[5,120],[5,695],[0,695]]);
    for(let i=0;i<rod.pos.length;i++){
      const p=rod.pos[i],v=rod.norm[i],y=p[1]*1000;
      const t=Math.max(0,Math.min(1,(y-40)/80));
      const offset=5.8+.1*(40*t*t+Math.max(0,y-120));
      p[0]+=a*offset/1000;p[2]+=b*offset/1000;
      v[1]-=.1*t*(v[0]*a+v[2]*b);
      rod.norm[i]=v.map(c=>c/Math.hypot(...v));
    }
    metal('Mount',x+63*a,z+63*b,[[0,691],[7,691],[8,692],[8,695],[15,696],[15,698.5],[0,698.5]]);
  }
}
const points=meshes.flatMap(m=>m.pos);
def.dimensions_m.forEach((size,k)=>{
  const values=points.map(p=>p[k]),lo=k===1?0:-size/2;
  assert(Math.abs(Math.min(...values)-lo)<1e-7 && Math.abs(Math.max(...values)-lo-size)<1e-7);
});
const glb=encodeGlb(def,meshes,materials,[]);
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
