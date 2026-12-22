// The honey oak and the cream mineral plaster that came from the retired Warm
// Living pack, redrawn at 2048 px: straight-grained oak for the wood pack and a
// softly mottled plaster for the wall pack. Both tiles are seamless.
//   node Scripts/AssetBuilders/build_warm_surfaces.mjs [preview folder]
import fs from 'node:fs';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';

const N=2048;
const packs=new URL('../../SourceAssets/material-packs/',import.meta.url);
const {floor,min,max,sqrt,abs}=Math;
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
const srgb=v=>Math.round(255*max(0,min(1,v<=.0031308?12.92*v:1.055*Math.pow(v,1/2.4)-.055)));
const linear=c=>c.map(v=>(v/=255,v<=.04045?v/12.92:Math.pow((v+.055)/1.055,2.4)));
const mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*t);
const sha=b=>createHash('sha256').update(b).digest('hex');

// surface(x,y) returns {rgb: linear colour, h: height 0..1, rough}.
function bake(folder,id,name,tile,depth,source,surface){
  const height=new Float32Array(N*N), color=Buffer.alloc(N*N*3), normal=Buffer.alloc(N*N*3), rough=Buffer.alloc(N*N*3);
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const k=y*N+x, s=surface(x,y);
    height[k]=s.h;
    for(let c=0;c<3;c++)color[3*k+c]=srgb(s.rgb[c]);
    rough.fill(Math.round(255*s.rough),3*k,3*k+3);
  }
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const k=y*N+x;
    const dx=depth*(height[y*N+(x+N-1)%N]-height[y*N+(x+1)%N])/2;
    const dy=depth*(height[((y+1)%N)*N+x]-height[((y+N-1)%N)*N+x])/2, f=1/sqrt(1+dx*dx+dy*dy);
    normal[3*k]=Math.round(127.5+127.5*dx*f);
    normal[3*k+1]=Math.round(127.5+127.5*dy*f);
    normal[3*k+2]=Math.round(127.5+127.5*f);
  }
  const files={[id+'_Color.png']:png(N,N,color),[id+'_NormalGL.png']:png(N,N,normal),[id+'_Roughness.png']:png(N,N,rough)};
  const names=Object.keys(files), out=new URL(folder,packs);
  const entry={Id:id,Name:name,DefaultSize:tile,DefaultHeight:tile,NormalDepth:1,RoughnessScale:1,MirrorRepeat:false,
    SampleRegion:[0,0,1,1],Sha256:Object.fromEntries(names.map(n=>[n,sha(files[n])])),Source:source,
    Color:names[0],Normal:names[1],Roughness:names[2]};
  fs.mkdirSync(out,{recursive:true});
  for(const n of names)fs.writeFileSync(new URL(n,out),files[n]);
  fs.writeFileSync(new URL('material.json',out),JSON.stringify(entry,null,2)+'\n');
  console.log(names.map(n=>n+' '+files[n].length).join('\n'));
  if(process.argv[2]){
    // A lit look at a corner of the tile, for judging it without the application.
    const S=640, L=[-.3,.3,.9], view=Buffer.alloc(S*S*3);
    for(let y=0;y<S;y++)for(let x=0;x<S;x++){
      const k=y*N+x, n=[0,1,2].map(c=>normal[3*k+c]/127.5-1);
      const lit=max(0,n[0]*L[0]+n[1]*L[1]+n[2]*L[2])*.95+.14;
      for(let c=0;c<3;c++)view[3*(y*S+x)+c]=min(255,Math.round(color[3*k+c]*lit));
    }
    fs.writeFileSync(process.argv[2]+'/'+id+'.png',png(S,S,view));
  }
}

// Quarter-sawn oak: the grain runs straight up the tile, in bands of several
// widths that drift sideways a little, with open pores and pale ray flecks.
const oakLight=linear([232,180,116]), oakDark=linear([182,120,60]), oakPore=linear([140,88,40]);
bake('wood/natural-oak/','natural-oak','木作 · 天然橡木',.65,5,
  'Procedural straight-grained oak in the colours of the retired Warm Living pack.',(x,y)=>{
  const drift=22*(noise(x,y,256,1024,1)-.5)+7*(noise(x,y,64,512,2)-.5);
  const u=((x+drift)%N+N)%N;
  const band=.2*noise(u,y,64,2048,3)+.22*noise(u,y,16,2048,4)+.28*noise(u,y,8,1024,5)+.3*noise(u,y,4,1024,6);
  const fine=noise(u,y,2,256,7);
  // Pores are short dark dashes that follow the grain, densest in the early wood.
  const pore=noise(u,y,2,16,8)*noise(u,y,2,32,9);
  const open=max(0,pore-.5)*2.4*(.45+band);
  const ray=max(0,noise(u,y,32,8,10)*noise(u,y,8,128,11)-.52)*1.8;
  const tone=min(1,max(0,-.05+1.5*band+.3*(fine-.5)));
  let rgb=mix(oakLight,oakDark,tone);
  rgb=mix(rgb,oakPore,min(.6,open));
  rgb=rgb.map(v=>v*(1+.22*ray)*(.96+.08*noise(x,y,512,512,12)));
  return {rgb,h:.55-.35*min(1,open)+.12*(.5-tone)+.03*fine,rough:.5+.12*min(1,open)+.06*(fine-.5)};
});

// Mineral plaster: a matt cream wall with soft trowel clouds and a fine grain.
const cream=linear([224,204,180]);
bake('walls/cream-plaster/','cream-plaster','牆面 · 暖米色礦物塗料',1.1,2.2,
  'Procedural mineral plaster in the colours of the retired Warm Living pack.',(x,y)=>{
  const cloud=.5*noise(x,y,512,512,21)+.3*noise(x,y,256,128,22)+.2*noise(x,y,64,64,23);
  const trowel=noise(x,y,128,16,24)*noise(x,y,32,256,25);
  const grain=.6*noise(x,y,2,2,26)+.4*noise(x,y,4,4,27);
  const pit=max(0,noise(x,y,8,8,28)*noise(x,y,16,16,29)-.55)*2.2;
  const shade=.9+.16*cloud+.05*(trowel-.25)+.05*(grain-.5)-.12*pit;
  return {rgb:cream.map((v,c)=>v*shade*(c===2?.985+.03*cloud:1)),
    h:.5+.22*(cloud-.5)+.18*(trowel-.25)+.1*(grain-.5)-.3*pit,rough:.9+.06*(grain-.5)-.04*(cloud-.5)};
});
