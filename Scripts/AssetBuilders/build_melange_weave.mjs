// Charcoal melange plain weave for the fabric pack, after the user's photographs
// of the grey sofa: 256 threads each way across a 24 cm tile, 2048 px, seamless.
//   node Scripts/AssetBuilders/build_melange_weave.mjs [preview.png]
import fs from 'node:fs';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';

const N=2048, THREADS=256, PITCH=N/THREADS, TILE=.24;
const out=new URL('../../SourceAssets/material-packs/fabrics/charcoal-melange-weave/',import.meta.url);
const {PI,sin,cos,sqrt,floor,min,max}=Math;
const hash=(x,y,s)=>{
  let h=Math.imul(x,374761393)^Math.imul(y,668265263)^Math.imul(s,1274126177);
  h=Math.imul(h^h>>>13,1274126177);
  return ((h^h>>>16)>>>0)/4294967295;
};
// Value noise that repeats with the tile. cx and cy are the cell sizes in pixels.
function noise(x,y,cx,cy,seed){
  const px=N/cx, py=N/cy, gx=x/cx, gy=y/cy, x0=floor(gx), y0=floor(gy);
  const fx=gx-x0, fy=gy-y0, sx=fx*fx*(3-2*fx), sy=fy*fy*(3-2*fy);
  const at=(i,j)=>hash(((i%px)+px)%px,((j%py)+py)%py,seed);
  return (at(x0,y0)*(1-sx)+at(x0+1,y0)*sx)*(1-sy)+(at(x0,y0+1)*(1-sx)+at(x0+1,y0+1)*sx)*sy;
}
const height=new Float32Array(N*N), tone=new Float32Array(N*N);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
  // Hand-spun yarn: the threads drift a little and vary in thickness.
  const wx=x+1.3*(noise(x,y,64,256,1)-.5)*2, wy=y+1.3*(noise(x,y,256,64,2)-.5)*2;
  const i=((floor(wx/PITCH)%THREADS)+THREADS)%THREADS, j=((floor(wy/PITCH)%THREADS)+THREADS)%THREADS;
  const u=wx/PITCH-floor(wx/PITCH), v=wy/PITCH-floor(wy/PITCH);
  const warp=(i+j)%2===0;
  // The thread on top is round across its width and arches over the one it crosses.
  const across=warp?u:v, along=warp?v:u;
  const h=Math.pow(sin(PI*across),.7)*(.55+.45*sin(PI*along));
  // Melange: every thread is spun from light and dark fibres, so its shade changes
  // along its length; a few threads carry a pale slub.
  const id=warp?i:j, run=warp?wy:wx;
  const sx=warp?i*PITCH:run, sy=warp?run:j*PITCH;
  const blend=warp?noise(sx,sy,PITCH,4*PITCH,3+id%7):noise(sx,sy,4*PITCH,PITCH,11+id%7);
  const fleck=hash(i,j,23), thread=hash(id,warp?1:2,5);
  let t=.78+.3*blend+.14*(thread-.5);
  // Salt and pepper: pale fibres surface on some crossings, dark ones on others.
  if(fleck>.8)t+=2.6*(fleck-.8);
  else if(fleck<.12)t-=1.6*(.12-fleck);
  const fibre=noise(x,y,2,2,6);
  height[y*N+x]=h*(.85+.3*thread)+.06*(fibre-.5);
  tone[y*N+x]=t*(.93+.14*fibre);
}
const color=Buffer.alloc(N*N*3), normal=Buffer.alloc(N*N*3), rough=Buffer.alloc(N*N*3);
const srgb=v=>Math.round(255*max(0,min(1,v<=.0031308?12.92*v:1.055*Math.pow(v,1/2.4)-.055)));
const base=[.118,.104,.098];    // linear warm charcoal
const depth=PITCH*.3;            // thread relief in pixels
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
  const k=y*N+x, h=height[k];
  const l=height[y*N+(x+N-1)%N], r=height[y*N+(x+1)%N];
  const u=height[((y+N-1)%N)*N+x], d=height[((y+1)%N)*N+x];
  const dx=depth*(l-r)/2, dy=depth*(d-u)/2, f=1/sqrt(1+dx*dx+dy*dy);
  normal[3*k]=Math.round(127.5+127.5*dx*f);
  normal[3*k+1]=Math.round(127.5+127.5*dy*f);
  normal[3*k+2]=Math.round(127.5+127.5*f);
  // The gaps between threads are in shadow.
  const shade=(.55+.45*min(1,h*1.25))*tone[k]*(.975+.05*noise(x,y,512,512,8));
  for(let c=0;c<3;c++)color[3*k+c]=srgb(base[c]*shade);
  rough.fill(Math.round(255*(.95-.06*h)),3*k,3*k+3);
}
const files={
  'charcoal-melange-weave_Color.png':png(N,N,color),
  'charcoal-melange-weave_NormalGL.png':png(N,N,normal),
  'charcoal-melange-weave_Roughness.png':png(N,N,rough)};
const sha=b=>createHash('sha256').update(b).digest('hex');
const names=Object.keys(files);
const entry={Id:'charcoal-melange-weave',Name:'深灰編織布',DefaultSize:TILE,DefaultHeight:TILE,NormalDepth:1,
  RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],
  Sha256:Object.fromEntries(names.map(n=>[n,sha(files[n])])),
  Source:'Procedural melange plain weave based on user reference photographs.',
  Color:names[0],Normal:names[1],Roughness:names[2]};
fs.mkdirSync(out,{recursive:true});
for(const n of names)fs.writeFileSync(new URL(n,out),files[n]);
fs.writeFileSync(new URL('material.json',out),JSON.stringify(entry,null,2)+'\n');
console.log(names.map(n=>n+' '+files[n].length).join('\n'));

// A lit look at a corner of the tile, for judging it without the application.
if(process.argv[2]){
  const S=640, L=[-.3,.3,.9], view=Buffer.alloc(S*S*3);
  for(let y=0;y<S;y++)for(let x=0;x<S;x++){
    const k=y*N+x, n=[0,1,2].map(c=>normal[3*k+c]/127.5-1);
    const lit=max(0,n[0]*L[0]+n[1]*L[1]+n[2]*L[2])*.95+.18;
    for(let c=0;c<3;c++)view[3*(y*S+x)+c]=min(255,Math.round(color[3*k+c]*lit));
  }
  fs.writeFileSync(process.argv[2],png(S,S,view));
}
