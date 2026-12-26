import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';

const W=1920,H=1080,size=.24;
const {floor,sin,cos,sqrt,PI,max,min,round}=Math;
const wrap=(v,n)=>(v%n+n)%n;
const byte=v=>max(0,min(255,round(v)));
let seed;
const rand=()=>((seed=Math.imul(1664525,seed)+1013904223>>>0)/4294967296)-.5;
function noise(n){
  const a=Float32Array.from({length:n*n},rand);
  return (x,y)=>{
    const u=x*n/W,v=y*n/H,i=floor(u),j=floor(v),p=u-i,q=v-j;
    const row=k=>a[k%n*n+i]*(1-p)+a[k%n*n+(i+1)%n]*p;
    return row(j)*(1-q)+row(j+1)*q;
  };
}
const fabrics=[
  {id:'wheat-brown',name:'麥田棕',seed:12701,strength:3.5,cols:80,rows:44},
  {id:'plain-yellow',name:'平紋黃',seed:57191,strength:1.5,cols:300,rows:274,tone:[182,134,67]},
  {id:'olive-weave',name:'橄欖綠細織布',seed:37193,strength:1.35,cols:316,rows:298,tone:[123,126,75]}
];
for(const fabric of fabrics){
  const {id,name,cols,rows,strength}=fabric;
  if(process.argv.includes('--olive') && id!=='olive-weave')continue;
  if(process.argv.includes('--yellow') && id!=='plain-yellow')continue;
  seed=fabric.seed;
  const out=new URL('../../SourceAssets/material-packs/fabrics/'+id+'/',import.meta.url);
  const slub=noise(256),nap=noise(512),drift=noise(32),dye=noise(8);
  const color=Buffer.alloc(W*H*3),normal=Buffer.alloc(W*H*3),rough=Buffer.alloc(W*H*3);
  const height=new Float32Array(W*H);
  if(id==='wheat-brown'){
    // Raised, staggered yarns at approximately 3 mm intervals.
    const yarns=Array.from({length:cols},()=>({phase:rand(),tone:rand()}));
    const stitches=Array.from({length:rows*cols},()=>({tone:rand(),lean:rand(),rise:rand(),width:rand()}));
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){
      const k=y*W+x,s=slub(x,y),f=nap(x,y),grain=rand();
      const u=x*cols/W+.32*drift(x,y)+.13*s+.08*f;
      const col=wrap(round(u),cols),yarn=yarns[col];
      const v=y*rows/H+yarn.phase+.15*drift(y*W/H,x*H/W)+.09*s+.04*f;
      const stitch=stitches[wrap(round(v),rows)*cols+col];
      const b=2*(v-round(v)),a=(2*(u-round(u))+b*.24*stitch.lean)/(1+.18*stitch.width);
      const crown=sqrt(max(0,1-a*a-.84*b**4));
      const twist=sin(PI*(3*b+1.7*a+s));
      const fuzz=.45*f+.30*s+.18*grain+.07*sin(PI*(18*a+5*b+s));
      const h=crown*(.94+.18*stitch.rise+.095*twist)+.21*fuzz;
      height[k]=h;
      const light=49*(h-.62)+39*stitch.tone+12*yarn.tone+54*fuzz+19*grain+12*dye(x,y)+8*twist;
      color[k*3]=byte(189+light);
      color[k*3+1]=byte(127+light+9*stitch.tone);
      color[k*3+2]=byte(80+.91*light+12*stitch.tone);
      rough.fill(byte(238-19*h+17*fuzz),k*3,k*3+3);
    }
    // Short curved fibres cross stitch boundaries. Wrap strokes across the tile edges.
    for(let i=0;i<395000;i++){
      let x=rand()*W,y=rand()*H,angle=rand()*2*PI;
      const bend=rand()*.36,length=10+round((rand()+.5)*40),tone=rand()*70+10;
      for(let j=0;j<length;j++){
        angle+=bend+rand()*.28;x+=cos(angle)*W/4096;y+=sin(angle)*H/4096;
        const k=wrap(round(y),H)*W+wrap(round(x),W),weight=sin(PI*j/length);
        for(let c=0;c<3;c++)color[3*k+c]=byte(color[3*k+c]+tone*weight);
        height[k]+=.055*weight;
      }
    }
  }else{
    // Alternate warp and weft at every crossing. Even thread counts preserve parity across seams.
    assert(cols%2===0 && rows%2===0);
    const warp=Array.from({length:cols},rand),weft=Array.from({length:rows},rand);
    for(let y=0;y<H;y++)for(let x=0;x<W;x++){
      const k=y*W+x,f=nap(x,y),s=slub(x,y),grain=rand();
      const u=x*cols/W+.25*drift(x,y)+.34*s+.21*f;
      const v=y*rows/H+.25*drift(y*W/H,x*H/W)+.38*slub(y*W/H,x*H/W)+.24*nap(y*W/H,x*H/W);
      const over=.5+.5*cos(PI*u)*cos(PI*v);
      const a=.5+.5*cos(2*PI*u),b=.5+.5*cos(2*PI*v);
      const h=.48*(a*over+b*(1-over))+.17*a+.11*b+.26*f+.15*grain+.03*sin(PI*6*(u+v+s));
      height[k]=h;
      const fibres=warp[wrap(round(u),cols)]*.7+weft[wrap(round(v),rows)]*.3;
      const light=31*(h-.39)+14*fibres+20*grain+21*s+17*dye(x,y)+9*drift(x,y);
      color[3*k]=byte(fabric.tone[0]+light);
      color[3*k+1]=byte(fabric.tone[1]+.94*light);
      color[3*k+2]=byte(fabric.tone[2]+.76*light);
      rough.fill(byte(228-19*h+13*f+9*grain),3*k,3*k+3);
    }
  }
  const at=(x,y)=>height[wrap(y,H)*W+wrap(x,W)];
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const dx=strength*W/4096*(at(x-1,y)-at(x+1,y)),dy=strength*H/4096*(at(x,y+1)-at(x,y-1));
    const k=3*(y*W+x),inv=127.5/Math.hypot(dx,dy,1);
    normal[k]=byte(127.5+dx*inv);normal[k+1]=byte(127.5+dy*inv);normal[k+2]=byte(127.5+inv);
  }
  const entry={Id:id,Name:name,DefaultSize:size,DefaultHeight:size,NormalDepth:1,RoughnessScale:1,
    MirrorRepeat:false,SampleRegion:[0,0,1,1],Sha256:{},Source:'Procedural upholstery based on the supplied fabric photographs.'};
  function save(name,data){
    const file=new URL(name,out);
    if(process.argv.includes('--check'))assert(fs.readFileSync(file).equals(Buffer.from(data)),name);
    else {fs.mkdirSync(out,{recursive:true});fs.writeFileSync(file,data);}
  }
  for(const [key,map] of Object.entries({Color:color,Normal:normal,Roughness:rough})){
    const name=id+'_'+(key==='Normal'?'NormalGL':key)+'.png',bytes=png(W,H,map);
    entry[key]=name;entry.Sha256[name]=createHash('sha256').update(bytes).digest('hex');
    save(name,bytes);
  }
  save('material.json',JSON.stringify(entry,null,2)+'\n');
  if(process.argv.includes('--preview')){
    const w=800,h=480,view=Buffer.alloc(w*h*3);
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const p=3*(y*W+x),light=.55+.52*(-.42*(normal[p]-128)+.35*(normal[p+1]-128)+.84*(normal[p+2]-128))/127;
      for(let c=0;c<3;c++)view[3*(y*w+x)+c]=byte(color[p+c]*light);
    }
    fs.writeFileSync(new URL('../../Saved/'+id+'.png',import.meta.url),png(w,h,view));
  }
  console.log(id, W, H, entry.Name);
}
