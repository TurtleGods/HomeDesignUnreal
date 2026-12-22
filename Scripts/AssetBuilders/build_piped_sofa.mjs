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
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];

const tile=240,meshes=[],tau=2*PI;
const cushion=makeCushion.bind(null,meshes,tile);
const bell=x=>exp(-x*x);

// Continuous fabric welt following a section through the inflated panel.
function welt(name,slot,surface,x,r){
  const m={name,material:slot,pos:[],norm:[],uv:[],ind:[]};
  const path=[];
  for(let i=0;i<4;i++)for(let j=0;j<48;j++){
    const t=j/24-1;
    path.push(surface([x,...[[t,-1],[1,t],[-t,1],[-1,-t]][i]]));
  }
  const count=path.length,at=i=>path[(i+count)%count];
  let length=0;
  for(let i=0;i<=count;i++){
    const tangent=unit(sub(at(i+1),at(i-1)));
    const a=unit(cross(tangent,[1,0,0])),b=cross(tangent,a);
    if(i)length+=hypot(...sub(at(i),at(i-1)));
    for(let j=0;j<=10;j++){
      const angle=tau*j/10,n=a.map((v,k)=>v*cos(angle)+b[k]*sin(angle));
      m.pos.push(at(i).map((v,k)=>v+r*n[k]));
      m.norm.push(n);
      m.uv.push([j/10*tau*r*1000/tile,length*1000/tile]);
      const p=11*i+j;
      if(j<10&&i<count)m.ind.push(p,p+1,p+12,p,p+12,p+11);
    }
  }
  meshes.push(m);
}

// Two wide seat modules, with a usable depth from -165 to +495 mm.
// The shoulder and rear panels swell outwards above a tucked-in foot.
for(const side of [-1,1]){
  const tag=side<0?'Left ':'Right ';
  const seat=cushion(tag+'seat',0,side,[-1,9,-262],[894,420,495],
    [[23,34],[20,61],[50,40]],([x,y,z],u,v,w)=>[
      x+10*u*sin(v*PI)+8*u*v,
      y+v*(34*sin(u*PI)*sin(w*PI)+16*sin(PI*u)+10*sin(PI*w)),
      z+9*w*sin(u*PI)*sin(v*PI)+2*w*bell((v-.1)/.12)*cos(65*u)
    ],[36,24,36]);
  welt(tag+'seat edging',0,seat,-.536,.0027);
  const back=cushion(tag+'backrest',1,side,[-4,9,-495],[1042,762,-165],
    [[16,112],[42,128],[129,144]],([x,y,z],u,v,w)=>[
      x+54*u*v,
      y+v*(9*bell(u/.065)-8*sin(PI*u)+5*sin(PI*w)),
      z-64*v+(2*w-1)*(66*sin(PI*v)+20*sin(PI*u)*sin(PI*v))
    ],[40,40,24]);
  welt(tag+'back welt',1,back,-.52,.0038);
  const arm=cushion(tag+'arm',2,side,[776,9,-449],[1150,766,456],
    [[172,183],[62,118],[126,60]],([x,y,z],u,v,w)=>{
      const ridge=bell((u-.5)/.12);
      const gathers=2.6*sin(112*v+9*u)*bell((v-.88)/.14)*w**7;
      return [
        x+102*v+(2*u-1)*(93*sin(PI*v)+12*sin(PI*w)),
        y+v*(22*w**7*ridge+8*ridge-10*sin(PI*w)),
        z+48*v-105*(1-w)*sin(PI*v)+w*(13*ridge+gathers)
      ];
    },[32,48,40]);
  welt(tag+'arm welt',2,arm,0,.006);
  cushion(tag+'recessed foot',0,side,[20,0,-340],[917,26,348],
    [[10,10],[6,6],[10,10]],p=>p,[8,8,8]);
}
// Keep the outermost cord inside the specified overall height.
const top=Math.max(...meshes.map(m=>Math.max(...m.pos.map(p=>p[1]))));
for(const m of meshes)if(m.material===2)for(const p of m.pos)p[1]*=.77/top;

const N=1024;
function fabric(green){
  const id=green?'ink-green-weave':'navy-fine-weave',name=green?'墨綠粗織布':'深藍細織布';
  const tone=green?[93,106,78]:[34,61,83];
  const maps=Array.from({length:4},()=>Buffer.alloc(3*N*N));
  const [color,normal,rough,orm]=maps,H=new Float32Array(N*N);
  let seed=green?1985:917;
  const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)-.5;
  // Periodic value noise for variation in yarn thickness, dye and brushed nap.
  const layers=[4,12,36,96].map(n=>{
    const values=Float32Array.from({length:n*n},rand);
    return (x,y)=>{
      const u=x*n/N,v=y*n/N,i=Math.floor(u),j=Math.floor(v);
      const row=k=>values[k%n*n+i]*(1-u+i)+values[k%n*n+(i+1)%n]*(u-i);
      return row(j)*(1-v+j)+row(j+1)*(v-j);
    };
  });
  const yarn=Float32Array.from({length:512},rand);
  for(let j=0;j<N;j++)for(let i=0;i<N;i++){
    const p=j*N+i,x=i/N,y=j/N;
    const fuzz=rand(),wav=layers[2](i,j),slub=layers[3](i,j);
    const a=x*(green?126:186)+.3*wav+.13*slub+.07*sin(tau*5*y);
    const b=y*(green?132:222)+.27*slub+.08*cos(tau*9*x);
    const warp=cos(tau*a),weft=cos(tau*b),over=.5+.5*cos(PI*a)*cos(PI*b);
    const h=(warp*over+weft*(1-over))*(green?.48:.29)+.16*weft+.28*fuzz;
    H[p]=h;
    const dye=yarn[Math.round(a)%(green?126:186)]+yarn[230+Math.round(b)%(green?132:222)];
    const light=(green?30:18)*h+(green?17:6)*dye+12*layers[0](i,j)+9*layers[1](i,j)+10*wav+13*slub+12*fuzz;
    const r=clamp(Math.round((green?224:209)-h*23+15*fuzz),165,250);
    for(let k=0;k<3;k++){
      color[3*p+k]=clamp(Math.round(tone[k]+light),0,255);
      rough[3*p+k]=r;orm[3*p+k]=[255,r,0][k];
    }
  }
  const h=(x,y)=>H[(x&1023)+N*(y&1023)];
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const n=unit([h(x-1,y)-h(x+1,y),h(x,y+1)-h(x,y-1),1.2]);
    n.forEach((c,k)=>normal[3*(y*N+x)+k]=Math.round(127.5*(1+c)));
  }
  const entry={Id:id,Name:name,DefaultSize:tile/1000,DefaultHeight:tile/1000,NormalDepth:1,
    RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],Sha256:{},Source:'Procedural woven upholstery based on user photograph.'};
  const textures=maps.map(m=>png(N,N,m));
  for(const [i,key] of ['Color','Normal','Roughness'].entries()){
    const file=id+'_'+(i===1?'NormalGL':key)+'.png';
    entry[key]=file;entry.Sha256[file]=hash(textures[i]);
    save('fabrics/'+id+'/'+file,textures[i]);
  }
  save('fabrics/'+id+'/material.json',JSON.stringify(entry,null,2)+'\n');
  return {entry,images:[textures[0],textures[1],textures[3]]};
}
const baseId='piped-sofa-230';
for(const green of [false,true]){
  const {entry,images}=fabric(green);
  const materials=['座墊','靠背','扶手'].map(part=>({name:entry.Name+'・'+part,
    pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
    normalTexture:{index:1}}));
  const id=green?baseId+'-'+entry.Id:baseId;
  const def={id,name:'三人座沙發 230 cm · '+entry.Name,file:'models/'+id+'.glb',dimensions_m:[2.3,.77,.99],
    properties:{type:'sofa',can_sit:true,seat_count:3,seat_height_ratio:42/77,seat_depth_ratio:66/99,
      seat_width_ratio:174/230,seat_back_ratio:-16.5/99},
    accuracy:'visual approximation',reference:'User photographs. Estimated seat height and width.',
    construction:{seats:3,seat_modules:2,seat_depth_mm:660,seat_height_mm:420,front:'+Z',
      fabric:entry.Id,repeat_mm:tile}};
  const glb=encodeGlb(def,meshes,materials,images,[entry.Name,entry.Name+' NormalGL',entry.Name+' ORM']);
  const doc=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
  const bounds=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
  def.dimensions_m.forEach((size,k)=>{
    const lo=Math.min(...bounds.map(b=>b.min[k])),hi=Math.max(...bounds.map(b=>b.max[k]));
    assert(abs(hi-lo-size)<1e-6&&abs(lo+(k===1?0:size/2))<1e-6,[k,lo,hi].join(','));
  });
  def.sha256=hash(glb);
  save(def.file,glb);
  save('source/'+id+'.json',JSON.stringify(def,null,2)+'\n');
  console.log(def.name,entry.Name,glb.length);
}
