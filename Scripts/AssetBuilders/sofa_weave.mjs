import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';

const root=new URL('../../SourceAssets/model-packs/sofa/',import.meta.url);
export const hash=data=>createHash('sha256').update(data).digest('hex');
export function save(path,data){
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

export const tile=240,meshes=[],tau=2*PI;

// Continuous fabric welt following a section through the inflated panel.
export function welt(name,slot,surface,x,r,axis=[1,0,0]){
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
    const a=unit(cross(tangent,axis)),b=cross(tangent,a);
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

const N=1024;
export function fabric(green,custom){
  const id=custom?.id??(green?'ink-green-weave':'navy-fine-weave'),name=custom?.name??(green?'墨綠粗織布':'深藍細織布');
  const tone=custom?.tone??(green?[93,106,78]:[34,61,83]);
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
