import {makeCushion} from './upholstery.mjs';
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb,png} from './furniture_assets.mjs';

const root=new URL('../../SourceAssets/model-packs/sofa/',import.meta.url);
const hash=data=>createHash('sha256').update(data).digest('hex');
function save(path,data){
  const file=new URL(path,root);
  if(process.argv.includes('--check'))assert(fs.readFileSync(file).equals(Buffer.from(data)),path);
  else {
    fs.mkdirSync(new URL('.',file),{recursive:true});
    fs.writeFileSync(file,data);
  }
}
const {abs,cos,sin,exp,sqrt,PI,hypot}=Math;
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const unit=v=>v.map(x=>x/hypot(...v));
// Tileable bouclé yarn. Scatter overlapping twisted loops on a 30 cm repeat.
// Heights, dye variation and the micro-normal all describe the same yarn.
const N=1024,tile=300;
const index=(x,y)=>(x&1023)+N*(y&1023);
const height=new Float32Array(N*N),dye=new Float32Array(N*N);
let seed=219108;
function random(){
  seed=(Math.imul(seed,1664525)+1013904223)>>>0;
  return seed/4294967296;
}
for(let i=0;i<61000;i++){
  const x=random()*N,y=random()*N,a=random()*PI,c=cos(a),s=sin(a);
  const r=2+random()*2.8,b=r*(.46+.45*random()),thick=.77+random()*.78;
  const lift=.45+random()*.7,shade=34*(random()-.5)+(random()<.08?18:0);
  for(let j=Math.floor(y)-8;j<=y+8;j++)for(let k=Math.floor(x)-8;k<=x+8;k++){
    const u=((k-x)*c+(j-y)*s)/r,v=((j-y)*c-(k-x)*s)/b;
    const d=(sqrt(u*u+v*v)-1)*b/thick;
    if(abs(d)>2)continue;
    const h=lift*exp(-d*d)*(.9+.16*u+.1*sin(u*8+v*2));
    const p=index(k,j);
    if(h>height[p]){height[p]=h;dye[p]=shade+sin(14*d+u*5)*5;}
  }
}
const maps=Array.from({length:4},()=>Buffer.alloc(N*N*3));
const [color,normal,rough,orm]=maps;
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
  const p=index(x,y),h=height[p],noise=random()-.5;
  const n=unit([height[index(x-1,y)]-height[index(x+1,y)],height[index(x,y+1)]-height[index(x,y-1)],.91]);
  const l=dye[p]+(h-.62)*46+noise*34+2*cos(2*PI*(4*x+7*y)/N);
  const gloss=clamp(Math.round(243-23*h+noise*21),188,255);
  for(let k=0;k<3;k++){
    color[3*p+k]=clamp(Math.round([99,100,84][k]+l),0,255);
    normal[3*p+k]=Math.round(127.5*(1+n[k]));
    rough[3*p+k]=gloss;
    orm[3*p+k]=[255,gloss,0][k];
  }
}
const surface={Id:'teddy-olive',Name:'灰橄欖綠泰迪圈絨',DefaultSize:.3,DefaultHeight:.3,
  NormalDepth:1,RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],Sha256:{},
  Source:'Procedural loop pile upholstery based on user reference photographs.'};
const textures=maps.map(data=>png(N,N,data));
for(const [i,key] of ['Color','Normal','Roughness'].entries()){
  const name='TeddyOlive_'+(i===1?'NormalGL':key)+'.png';
  surface[key]=name;
  surface.Sha256[name]=hash(textures[i]);
  save('fabrics/teddy-olive/'+name,textures[i]);
}
save('fabrics/teddy-olive/material.json',JSON.stringify(surface,null,2)+'\n');

// Local units are mm. +Z points forward. The back face of the seating area
// is at -110 and the cushion nose is at 540, giving 650 mm usable depth.
const meshes=[];
const cushion=makeCushion.bind(null,meshes,tile);
const bell=x=>exp(-x*x);
for(const side of [-1,1]){
  const label=side<0?'Left ':'Right ';
  cushion(label+'plinth',3,side,[-1,0,-414],[875,143,366],[[12,60],[25,45],[46,52]],
    ([x,y,z])=>[x,y,z],[12,10,12]);
  cushion(label+'back',1,side,[-3,91,-540],[960,760,-110],[[19,158],[79,158],[155,176]],
    ([x,y,z],u,v,w)=>[
      x+34*v*u+6*sin(PI*v)*u,
      y-23*u**3+12*sin(PI*w)*v,
      z-92*v+13*(2*w-1)*sin(PI*u)*sin(PI*v)+12*bell((v-.5)/.27)*w
    ],[36,32,24]);
  cushion(label+'arm',2,side,[835,0,-444],[1095,563,449],[[124,130],[120,187],[163,151]],
    ([x,y,z],u,v,w)=>[
      x+8*sin(PI*v)+11*(2*u-1)*sin(PI*w)*sin(PI*v),
      y+v*(11*sin(PI*w)-18*w**3)-6*bell((u-.5)/.04)*v,
      z+14*v+10*sin(PI*v)*(2*w-1)
    ],[24,28,32]);
  cushion(label+'seat',0,side,[-2,91,-232],[933,420,540],[[31,131],[132,157],[105,137]],
    ([x,y,z],u,v,w)=>[
      x+u**3*(59*w**4-24*v)+6*sin(PI*w)*u,
      y+v*(28*sin(PI*u)*sin(PI*w)+8*sin(PI*w)+5*u)-6*(1-v)*sin(PI*u),
      z+18*sin(PI*u)*w+8*sin(PI*v)*w-1.1*bell((v-.44)/.045)*w
    ],[36,24,32]);
}
const materials=['座墊','靠背','扶手','底座'].map(part=>({
  name:'灰橄欖綠泰迪圈絨・'+part,
  pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
  normalTexture:{index:1}
}));
const id='teddy-sofa-olive-219';
const def={id,name:'灰橄欖綠泰迪雙人沙發 219 cm',file:'models/'+id+'.glb',dimensions_m:[2.19,.76,1.08],
  properties:{type:'sofa',can_sit:true,seat_height_ratio:42/76,seat_width_ratio:167/219,
    seat_depth_ratio:65/108,seat_back_ratio:-11/108},
  accuracy:'visual approximation',reference:'Five user photographs. Arm height, curvature and plinth estimated.',
  construction:{arm_width_mm:260,seat_height_mm:420,seat_depth_mm:650,clear_width_mm:1670,
    fabric:surface.Id,repeat_mm:tile,front:'+Z',seats:2}};
const glb=encodeGlb(def,meshes,materials,[textures[0],textures[1],textures[3]],['Teddy olive color','Teddy normal GL','Teddy ORM']);
const doc=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
const bounds=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
def.dimensions_m.forEach((v,k)=>{
  const lo=Math.min(...bounds.map(b=>b.min[k])),hi=Math.max(...bounds.map(b=>b.max[k]));
  assert(abs(hi-lo-v)<1e-6 && abs(lo+(k===1?0:v/2))<1e-6);
});
def.sha256=hash(glb);
save(def.file,glb);
save('source/'+id+'.json',JSON.stringify(def,null,2)+'\n');
console.log(id,glb.length,meshes.reduce((n,m)=>n+m.ind.length/3,0),'triangles');
