import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';
const dir=new URL('../../SourceAssets/pending/materials/green-kitkat/',import.meta.url);
const entry={Id:'green-kitkat',Name:'苔綠亮釉長條磚 · 319 × 302 mm',DefaultSize:.319,DefaultHeight:.302,
 NormalDepth:1,RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],Sha256:{},Source:'Procedural glaze based on user reference, 12 columns by 2 rows per sheet.'};
const N=1024,bytes=()=>Buffer.alloc(3*N*N),color=bytes(),rough=bytes(),normal=bytes(),h=new Float64Array(N*N);
const clamp=x=>Math.max(0,Math.min(1,x)),smooth=x=>clamp(x)**2*(3-2*clamp(x));
const tones=[.97,.91,1.04,.94,1.12,.98,.86,1.08,1.01,1.13,1.04,.94,1.07,.92,.96,1.1,.89,.97,1.04,.93,1.08,.99,1.13,1];
for(let j=0;j<N;j++)for(let i=0;i<N;i++){
 const k=j*N+i,u=(i+.5)*12/N,v=(j+.5)*2/N,t=Math.floor(u)+12*Math.floor(v);
 const x=(u%1-.5)*319/12,y=(v%1-.5)*151;
 const a=Math.abs(x)-319/24+2.45,b=Math.abs(y)-75.5+2.45;
 const d=1.45-Math.hypot(Math.max(a,0),Math.max(b,0))-Math.min(0,Math.max(a,b));
 const wave=Math.sin(.38*x+.12*y+t)+.56*Math.cos(.75*x-.049*y)+.4*Math.sin(.73*y+x);
 const grit=Math.sin(4523*k)*Math.cos(k*131.31),mask=smooth(d/.48);
 const light=tones[t]*(1+.032*wave+.032*grit-.14*Math.exp(-((d-1.5)**2)/2)+.18*Math.exp(-d*d));
 h[k]=.73*smooth(d/2.1)+mask*(.018*wave+.12*(1-(x/13.3)**2));
 for(let c=0;c<3;c++){
  color[3*k+c]=Math.round((1-mask)*([211,208,194][c]+grit*7)+mask*[65,98,50][c]*light);
  rough[3*k+c]=Math.round(202*(1-mask)+(44+wave*4+grit*3)*mask);
 }
}
const height=(x,y)=>h[((y+N)%N)*N+(x+N)%N];
for(let j=0;j<N;j++)for(let i=0;i<N;i++){
 const n=[(height(i-1,j)-height(i+1,j))*N/638,(height(i,j+1)-height(i,j-1))*N/604,1];
 n.forEach((a,c)=>normal[3*(j*N+i)+c]=Math.round(127.5+127.5*a/Math.hypot(...n)));
}
function save(name,data){
 const file=new URL(name,dir);
 if(process.argv.includes('--check'))assert(fs.readFileSync(file).equals(data));
 else {fs.mkdirSync(dir,{recursive:true});fs.writeFileSync(file,data);}
}
for(const [key,map] of Object.entries({Color:color,Normal:normal,Roughness:rough})){
 const name='GreenKitkat_'+(key==='Normal'?'NormalGL':key)+'.png',data=png(N,N,map);
 entry[key]=name;entry.Sha256[name]=createHash('sha256').update(data).digest('hex');save(name,data);
}
save('material.json',Buffer.from(JSON.stringify(entry,null,2)));
const W=638,H=604,preview=Buffer.alloc(W*H*3);
for(let j=0;j<H;j++)for(let i=0;i<W;i++){
 const k=3*(Math.floor((j%302+.5)*N/302)*N+Math.floor((i%319+.5)*N/319));
 const l=(normal[k]-128)*.65+(normal[k+1]-128)*.44;
 for(let c=0;c<3;c++)preview[(j*W+i)*3+c]=Math.min(255,Math.max(0,color[k+c]+l));
}
save('../../../../Saved/green-kitkat.png',png(W,H,preview));
