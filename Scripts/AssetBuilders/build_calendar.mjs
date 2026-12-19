import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
const dir=new URL('../../SourceAssets/pending/wall-art/',import.meta.url);
const id='calendar-april-2027',art=fs.readFileSync(new URL('source/'+id+'.png',dir));
assert(art.readUInt32BE(16)===1648 && art.readUInt32BE(20)===1648);
const def={id,name:'黑底大字月曆 · 2027 年 4 月',file:'models/'+id+'.glb',
 dimensions_m:[1.22,.92,.008],properties:{type:'object',can_sit:false,default_elevation_m:1.05},
 reference:'User photo, static April 2027 wall calendar',accuracy:'Estimated paper and binding thickness'};
const meshes=[],materials=['Calendar','Top binding','Black edges'].map((name,i)=>({name,pbrMetallicRoughness:{
 ...(i===2?{baseColorFactor:[.012,.009,.009,1]}:{baseColorTexture:{index:0}}),
 metallicFactor:0,roughnessFactor:i===1?.45:.83}}));
function slab(name,y,h,z,d,material,top,bottom){
 const front=[[-.61,y,z+d],[.61,y,z+d],[.61,h,z+d],[-.61,h,z+d]];
 const back=front.map(([x,y])=>[x,y,z]);
 function face(pos,norm,mat,uv){
  meshes.push({name:name+meshes.length,material:mat,pos,norm:pos.map(()=>norm),uv:uv??[[0,1],[1,1],[1,0],[0,0]],ind:[0,1,2,0,2,3]});
 }
 face(front,[0,0,1],material,[[179,bottom],[1539,bottom],[1539,top],[179,top]].map(p=>p.map(x=>x/1648)));
 face([...back].reverse(),[0,0,-1],2);
 [[0,-1,0],[1,0,0],[0,1,0],[-1,0,0]].forEach((n,i)=>{
  const j=(i+1)%4;face([back[i],back[j],front[j],front[i]],n,2);
 });
}
slab('Sheet',0,.92,-.004,.003,0,346,1368);
slab('Binding',.858,.92,-.001,.005,1,346,415);
const glb=encodeGlb(def,meshes,materials,[art]);
assert(glb.readUInt32LE(8)===glb.length && glb.includes(art));
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify({...def,pack_id:'homeform-art'},null,2))]]){
 const dest=new URL(file,dir);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(def.dimensions_m,glb.length);
