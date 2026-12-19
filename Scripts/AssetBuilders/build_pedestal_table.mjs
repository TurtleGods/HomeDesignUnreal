import fs from 'node:fs';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb,png} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';
const meshes=[];
const id='pale-wood-pedestal-table-90';
const def={id,name:'淺木黑色單柱圓桌 90 cm',file:'models/'+id+'.glb',dimensions_m:[.9,.725,.9],
 properties:{type:'table',can_sit:false},accuracy:'visual approximation',reference:'User product photo. Top thickness, fittings and metal base estimated.',
 construction:{top_thickness_m:.025,column_diameter_m:.05,base_diameter_m:.485}};
const materials=[{name:'Pale wood',pbrMetallicRoughness:{baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.42}},
 {name:'Satin black steel',pbrMetallicRoughness:{baseColorFactor:[.014,.014,.015,1],metallicFactor:.32,roughnessFactor:.48}}];
turn(meshes,'Veneered top',0,[[0,700],[448.5,700],[449.6,700.4],[450,701.5],[450,723.5],[449.6,724.6],[448.5,725],[0,725]],192);
const top=meshes[0];
top.uv=top.pos.map(([x,y,z],i)=>i<386||i>=top.pos.length-386?[.5+z/.91,.5+x/.91]:[.2+(y-.7)/.91,top.uv[i][0]*3]);
turn(meshes,'Circular plinth',1,[[0,0],[241,0],[242.5,1],[242.5,9],[241.5,10],[0,10]],160);
turn(meshes,'Centre post',1,[[0,10],[25,10],[25,693],[0,693]],80);
turn(meshes,'Mounting plate',1,[[0,693],[119,693],[120,694],[120,700],[0,700]],96);
const N=512,tex=Buffer.alloc(N*N*3);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){
 const t=x+9*Math.sin(y*.012+x*.024)+4*Math.sin(x*.055-y*.017);
 const l=1+.018*Math.sin(.26*t)+.012*Math.sin(1.9*t)+.02*Math.sin(t*.055)+.023*Math.sin(1234*x+532*y);
 [235,207,173].forEach((v,k)=>tex[3*(y*N+x)+k]=Math.round(v*l));
}
const pts=meshes.flatMap(m=>m.pos);
for(const [i,v] of def.dimensions_m.entries()){
 const p=pts.map(a=>a[i]);console.log(i,Math.min(...p),Math.max(...p));assert(Math.abs(Math.max(...p)-Math.min(...p)-v)<.0001);
}
const glb=encodeGlb(def,meshes,materials,[png(N,N,tex)]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2))]]){
 const dest=new URL('../../SourceAssets/pending/lounge/'+file,import.meta.url);
 if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
 else fs.writeFileSync(dest,data);
}
console.log(glb.length);
