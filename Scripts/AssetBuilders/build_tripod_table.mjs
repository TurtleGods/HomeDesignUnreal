import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const meshes=[];
const id='walnut-tripod-table-67';
const def={id,name:'胡桃木色三腳圓桌 67 cm',file:'models/'+id+'.glb',dimensions_m:[.67,.55,.67],
 properties:{type:'table',can_sit:false},accuracy:'visual approximation',reference:'User photo. Estimated 26 mm top, tapered splayed legs with supplied walnut C-0 swatch.',
 construction:{finish:"Walnut C-0",texture:"walnut-c0.png",top_thickness_m:.026,leg_count:3}};
const materials=[{name:'Walnut C-0',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.39}}];
turn(meshes,'Round top',0,[[0,524],[329,524],[331,524.6],[332,526],[335,547],[335,548],[334.5,549.4],[333,550],[0,550]],160);
const top=meshes[0];
top.uv=top.pos.map(([x,y,z],i)=>{
 if(i<322 || i>=top.pos.length-322)return [.5+.81*x,.452+.81*z];
 const u=top.uv[i][0]*3;
 return [.23+.54*Math.abs(1-(u%2)),.53+.81*(.55-y)];
});
for(let k=0;k<3;k++){
 const t=Math.PI*2*k/3,c=Math.sin(t),s=-Math.cos(t);
 turn(meshes,'Tapered leg '+k,0,[[0,0],[18,0],[19.6,.6],[20,2],[24,525],[0,525]],64);
 const m=meshes.at(-1);
 m.pos.forEach(([x,y,z],i)=>{
  const d=.297-.085*y;
  m.pos[i]=[x+c*d,y,z+s*d];
  const [a,b,f]=m.norm[i],v=b+.085*(a*c+f*s),l=Math.hypot(a,v,f);
  m.norm[i]=[a/l,v/l,f/l];
  m.uv[i]=[.27+.81*y,.285+.14*k+.056*Math.sin(m.uv[i][0]*2*Math.PI)];
 });
}
// Address only the inner veneer swatch in the supplied 1000 px sample card.
const tex=fs.readFileSync(new URL('../../SourceAssets/pending/lounge/source/walnut-c0.png',import.meta.url));
assert(tex.readUInt32BE(16)===1000 && tex.readUInt32BE(20)===1000);
for(const mesh of meshes)for(const [u,v] of mesh.uv)
 assert(u>=.227 && u<=.774 && v>=.178 && v<=.726);
const pts=meshes.flatMap(m=>m.pos);
for(const [i,v] of def.dimensions_m.entries()){
 const p=pts.map(a=>a[i]);console.log(i,Math.min(...p),Math.max(...p));assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<.0001);
}
const glb=encodeGlb(def,meshes,materials,[tex]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const dest=new URL('../../SourceAssets/pending/lounge/'+file,import.meta.url);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(glb.length);
