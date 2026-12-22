import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';

const root=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
const id='white-chrome-table-71';
const def={id,name:'白色雙層鍍鉻茶几 71 cm',file:'models/'+id+'.glb',dimensions_m:[.71,.47,.50],
  properties:{type:'table',can_sit:false},accuracy:'visual approximation',
  reference:'User photo and overall dimensions. Panel sizes, shelf height and tubing estimated.',
  construction:{top_mm:[610,500,19],shelf_mm:[694,452,18],shelf_surface_mm:155,tube_diameter_mm:24,bend_radius_mm:54}};
const meshes=[];
function finish(name,color,metallicFactor,roughnessFactor){
  return {name,pbrMetallicRoughness:{baseColorFactor:[...color,1],metallicFactor,roughnessFactor}};
}
const materials=[finish('Satin white',[.88,.88,.9],0,.36),finish('Chrome',[.74,.75,.79],1,.18),
  finish('Socket and glide',[.047,.05,.054],.1,.52)];
roundedBox(meshes,'Top',[.61,.019,.5],[0,.4605,0],0,.0012);
roundedBox(meshes,'Shelf',[.694,.018,.452],[0,.146,0],0,.0012);

// Sweep a round tube along the four quarter bends and their tangent straights.
function frame(z){
  const m={name:z>0?'Front loop':'Rear loop',material:1,pos:[],norm:[],uv:[],ind:[]};
  const rings=32,steps=20;
  for(let k=0;k<4;k++)for(let i=0;i<=steps;i++){
    const angle=(k+i/steps)*Math.PI/2,c=Math.cos(angle),s=Math.sin(angle);
    const x=k===0||k===3?289:-289,y=k<2?385:69;
    for(let j=0;j<rings;j++){
      const t=2*Math.PI*j/rings,a=Math.cos(t),b=Math.sin(t);
      m.pos.push([(x+(54+12*a)*c)/1000,(y+(54+12*a)*s)/1000,(z+12*b)/1000]);
      m.norm.push([a*c,a*s,b]);
      m.uv.push([(k+i/(steps+1))/4,j/rings]);
    }
  }
  const n=m.pos.length;
  for(let i=0;i<n;i++){
    const j=i%rings===rings-1?i+1-rings:i+1;
    m.ind.push(i,(i+rings)%n,j,j,(i+rings)%n,(j+rings)%n);
  }
  meshes.push(m);
}
for(const side of [-1,1]){
  frame(side*238);
  for(const end of [-1,1]){
    roundedBox(meshes,'Glide',[.032,.006,.015],[end*.264,.003,side*.238],2,.0015);
    for(const [x,y] of [[289,439],[343,146]]){
      turn(meshes,'Bolt',1,[[0,-16],[4,-16],[4,10],[6,10],[6,11],[5,12],[0,12]],24);
      turn(meshes,'Hex socket',2,[[0,11.6],[2.5,11.6],[2.5,12.1],[0,12.1]],6);
      for(const m of meshes.slice(-2)){
        m.pos=m.pos.map(([a,b,c])=>[end*x/1000+a,y/1000-side*c,side*(.2378+b)]);
        m.norm=m.norm.map(([a,b,c])=>[a,-side*c,side*b]);
      }
    }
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
