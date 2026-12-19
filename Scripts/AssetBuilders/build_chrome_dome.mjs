import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';

const out=fileURLToPath(new URL('../../SourceAssets/pending/lounge/',import.meta.url));
const id='chrome-dome-pendant-16';
const def={
  id,name:'鏡面半球吊燈 16 cm',file:'models/'+id+'.glb',dimensions_m:[.16,.73,.16],
  properties:{type:'lamp',can_sit:false,
    light:{enabled:true,kind:'spot',lumens:400,range_m:5,color_temperature_kelvin:3000,
      spot_angle_degrees:80,position_ratio:[0,.054795,0]},
    hanging:{shade_height_m:.13,shade_diameter_m:.16}},
  accuracy:'visual approximation',
  reference:'User photo. Body diameter 160 mm, height 130 mm. Bulb and dome profiles, finish, suspension and lighting inferred.',
  construction:{cord_length_m:.60,includes_ceiling_cup:true}
};
const materials=[
  ['Polished chrome',[.85,.86,.88],.085,1],
  ['White enamel lining',[.9,.89,.86],.35,.08],
  ['Frosted bulb',[.95,.92,.89],.43,0],
  ['Suspension cord',[.012,.012,.014],.65,0],
].map(([name,color,roughnessFactor,metallicFactor],i)=>({name,
  pbrMetallicRoughness:{baseColorFactor:[...color,1],roughnessFactor,metallicFactor},
  ...(i===2?{emissiveFactor:[.45,.31,.18]}:{})}));
const meshes=[];
import {turn as lathe} from './pendant_lathe.mjs';
const turn=(...args)=>lathe(meshes,...args);
function arc(radius,center,start,end,steps){
  return Array.from({length:steps+1},(_,i)=>{
    const t=(start+(end-start)*i/steps)*Math.PI/180;
    return [radius*Math.cos(t),center+radius*Math.sin(t)];
  });
}
turn('Globe',2,[[0,0],...arc(41,41,-85,60,29),[15,80],[15,86],[0,86]]);
turn('Porcelain socket',1,[[0,81],[17,81],[18,83],[18,109],[14,113],[0,113]],64);
// Concave lining and rolled edge meet at radius 78.5 mm.
turn('Inner reflector',1,[[0,114],...arc(78.5,35,85,0,34)]);
turn('Outer dome',0,[[78.5,35],[78.7,34.5],[79.25,34.25],[79.8,34.5],
  ...arc(80,35,0,87.5,35),[0,115]]);
turn('Finial washer',0,[[0,114],[11,114],[12,114.6],[12,115],[7,116.5],[0,116.5]],64);
turn('Cord fitting',0,[[0,116],[5.8,116],[6,116.3],[6,129.6],[5.6,130],[0,130]],64);
turn('Suspension cord',3,[[0,130],[3,130],[3,711],[0,711]],32);
turn('Ceiling cup',0,[[0,710],[37,710],[39,710.5],[40,712],[40,730],[0,730]],80);
function bounds(parts){
  const points=parts.flatMap(m=>m.pos);
  return [0,1,2].map(i=>Math.round(1000*(Math.max(...points.map(p=>p[i]))-Math.min(...points.map(p=>p[i])))));
}
assert.deepEqual(bounds(meshes.slice(0,6)),[160,130,160]);
assert.deepEqual(bounds(meshes),[160,730,160]);
const blue={
  id:'cobalt-blue-gloss',name:'亮面鈷藍',model:id,
  materials:[
    materials[0],materials[1],
    {name:'Cobalt globe',pbrMetallicRoughness:{baseColorFactor:[.009,.012,.26,1],metallicFactor:0,roughnessFactor:.27}},
    {name:'Blue flex',pbrMetallicRoughness:{baseColorFactor:[.006,.011,.16,1],metallicFactor:0,roughnessFactor:.52}},
    {name:'Gloss cobalt lacquer',pbrMetallicRoughness:{baseColorFactor:[.008,.012,.29,1],metallicFactor:.08,roughnessFactor:.19}}
  ],
  assignments:Object.fromEntries(meshes.map(m=>[m.name,['Outer dome','Ceiling cup'].includes(m.name)?4:m.material]))
};
const blueMeshes=meshes.map(m=>({...m,material:blue.assignments[m.name]}));
const preview=encodeGlb({...def,name:'鈷藍半球吊燈 16 cm'},blueMeshes,blue.materials,[]);
const glb=encodeGlb(def,meshes,materials,[]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],
  ['materials/'+id+'-cobalt.json',Buffer.from(JSON.stringify(blue,null,2)+'\n')],
  ['../../../Saved/cobalt-dome-16.glb',preview],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=path.join(out,file);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data),file);
  else {fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,data);}
}
console.log(id,glb.length,def.sha256);
