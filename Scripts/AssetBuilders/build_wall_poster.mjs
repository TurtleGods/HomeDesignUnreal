// Wall posters: a printed sheet, either bare (white paper edges and back) or in a thin wooden frame.
// Artwork is SourceAssets/pending/wall-art/source/<id>.png, stretched to the sheet, so keep it
// power-of-two (Unreal builds no mipmaps otherwise and the print shimmers from across the room).
// Usage: node Scripts/AssetBuilders/build_wall_poster.mjs [--check]
import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
const dir=new URL('../../SourceAssets/pending/wall-art/',import.meta.url);
const wood=fs.readFileSync(new URL('../../SourceAssets/wall-art/frame-oak.png',import.meta.url));
const posters=[
 // frame: rail width, depth, and a tint over the oak grain. Without one the sheet hangs bare.
 {id:'pan-dorobou-poster-b2',name:'麵包小偷木框海報 · 畫芯 51.5 × 72.8 cm',size:[.515,.728],elevation:1.13,
  frame:{width:.012,depth:.02,tint:[1,1,1,1]},
  reference:'User image, パンどろぼう poster artwork',accuracy:'B2 sheet assumed from the 1 : 1.41 artwork; frame section estimated'},
 {id:'ns-yard-framed-poster-b2',name:"N's YARD 木框海報 · 畫芯 51.5 × 72.8 cm",size:[.515,.728],elevation:1.13,
  frame:{width:.012,depth:.02,tint:[.66,.42,.45,1]},
  reference:"User photo of a framed N's YARD poster; print cropped from the photo",accuracy:'B2 sheet and frame section estimated; low-resolution print'},
 {id:'f1-movie-framed-poster-40x50',name:'F1 電影黑框海報 · 畫芯 40 × 50 cm',size:[.4,.5],elevation:1.25,
  frame:{width:.012,depth:.02,tint:[.035,.035,.035,1]},
  reference:'User image, F1 The Movie poster artwork',accuracy:'40 × 50 cm sheet assumed from the 4 : 5 artwork; frame section estimated'}
];
for(const {id,name,size:[W,H],elevation,frame,reference,accuracy} of posters){
 const art=fs.readFileSync(new URL('source/'+id+'.png',dir));
 const pot=n=>n>0&&!(n&(n-1));
 assert(art.toString('latin1',1,4)==='PNG' && pot(art.readUInt32BE(16)) && pot(art.readUInt32BE(20)),id+': artwork must be a power-of-two PNG');
 const F=frame?.width??0,D=frame?.depth??.003;
 const def={id,name,file:'models/'+id+'.glb',dimensions_m:[W+2*F,H+2*F,D].map(v=>+v.toFixed(4)),
  properties:{type:'object',can_sit:false,default_elevation_m:elevation},reference,accuracy};
 const materials=[{name:'Print',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.78}},
  frame?{name:'Frame',pbrMetallicRoughness:{baseColorTexture:{index:1},baseColorFactor:frame.tint,metallicFactor:0,roughnessFactor:.5}}
       :{name:'Paper',pbrMetallicRoughness:{baseColorFactor:[.9,.89,.86,1],metallicFactor:0,roughnessFactor:.9}}];
 const meshes=[],sheet=[[0,1],[1,1],[1,0],[0,0]];
 const face=(pos,norm,material,uv=sheet)=>meshes.push({name:'Part'+meshes.length,material,pos,norm:pos.map(()=>norm),uv,ind:[0,1,2,0,2,3]});
 // Corners counter-clockwise from the bottom left, seen from the front; b widens the rectangle.
 const ring=(b,z)=>[[-W/2-b,F-b,z],[W/2+b,F-b,z],[W/2+b,F+H+b,z],[-W/2-b,F+H+b,z]];
 const out=[[0,-1,0],[1,0,0],[0,1,0],[-1,0,0]];
 const print=ring(0,frame?D/2-.006:D/2),front=ring(F,D/2),back=ring(F,-D/2);
 face(print,[0,0,1],0);
 face([...back].reverse(),[0,0,-1],1);
 for(let i=0;i<4;i++){
  const j=(i+1)%4,s=i*.21,t=i%2?.78:.64,grain=[[s,0],[s,t],[s+.035,t],[s+.035,0]];
  face([back[i],back[j],front[j],front[i]],out[i],1,frame?grain:sheet);
  if(!frame)continue;
  const lip=ring(0,D/2);
  face([front[i],front[j],lip[j],lip[i]],[0,0,1],1,grain);
  face([lip[i],lip[j],print[j],print[i]],out[i].map(v=>-v),1,grain);
 }
 const glb=encodeGlb(def,meshes,materials,frame?[art,wood]:[art],['Poster print','Frame oak']);
 assert(glb.readUInt32LE(8)===glb.length && glb.includes(art));
 def.sha256=createHash('sha256').update(glb).digest('hex');
 for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify({...def,pack_id:'homeform-art'},null,2))]]){
  const dest=new URL(file,dir);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data),file);
  else fs.writeFileSync(dest,data);
 }
 console.log(id,def.dimensions_m,glb.length,def.sha256);
}
