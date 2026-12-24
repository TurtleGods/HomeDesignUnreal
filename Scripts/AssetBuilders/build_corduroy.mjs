// Orange wide-wale corduroy for the fabric pack, after the user's photographs of
// the orange swivel chair: 64 wales across a 24 cm tile, 2048 px, seamless.
//   node Scripts/AssetBuilders/build_corduroy.mjs [preview.png]
import fs from 'node:fs';
import {createHash} from 'node:crypto';
import {png} from './furniture_assets.mjs';

const N=2048, WALES=64, TILE=.24;
const out=new URL('../../SourceAssets/material-packs/fabrics/orange-corduroy/',import.meta.url);
import {corduroy} from './corduroy.mjs';
const {min,max}=Math;
const {color,normal,rough}=corduroy(N,WALES,[.87,.165,.009],true);
const files={
  'orange-corduroy_Color.png':png(N,N,color),
  'orange-corduroy_NormalGL.png':png(N,N,normal),
  'orange-corduroy_Roughness.png':png(N,N,rough)};
const sha=b=>createHash('sha256').update(b).digest('hex');
const names=Object.keys(files);
const entry={Id:'orange-corduroy',Name:'橘色燈芯絨',DefaultSize:TILE,DefaultHeight:TILE,NormalDepth:1,
  RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],
  Sha256:Object.fromEntries(names.map(n=>[n,sha(files[n])])),
  Source:'Procedural wide-wale corduroy based on user reference photographs.',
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
