import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';

const out=fileURLToPath(new URL('../../SourceAssets/pending/lounge/',import.meta.url));
const id='layered-silver-pendant-70';
const def={
  id,name:'銀色多層圓盤吊燈 70 cm',file:'models/'+id+'.glb',dimensions_m:[.70,.88,.70],
  properties:{type:'lamp',can_sit:false,
    light:{enabled:true,kind:'spot',lumens:600,range_m:5,color_temperature_kelvin:3000,
      spot_angle_degrees:80,position_ratio:[0,.056818,0]},
    hanging:{shade_height_m:.28,shade_diameter_m:.70}},
  accuracy:'visual approximation',
  reference:'User photo. Body diameter 700 mm, height 280 mm. Reflector profiles, finish, suspension and lighting inferred.',
  construction:{cord_length_m:.60,includes_ceiling_cup:true}
};
const materials=[
  ['Satin aluminium',[.73,.74,.75],.31,.91],
  ['Spun silver rim',[.81,.81,.80],.22,.95],
  ['Shadowed aluminium',[.42,.43,.44],.39,.81],
  ['Opal glass',[.95,.87,.77],.38,0],
  ['Black flex',[.012,.012,.014],.65,0],
].map(([name,color,roughnessFactor,metallicFactor],i)=>({name,
  pbrMetallicRoughness:{baseColorFactor:[...color,1],roughnessFactor,metallicFactor},
  ...(i===3?{emissiveFactor:[.45,.31,.18]}:{})}));
const meshes=[];
import {turn as lathe} from './pendant_lathe.mjs';
const turn=(...args)=>lathe(meshes,...args);
turn('Opal lens',3,[[0,0],[68,0],[70,0.4],[72,2],[78,9],[84,18],[87,26],[87,32],[0,32]]);
turn('Lower reflector',0,[[0,18],[135,18],[137,18.5],[138,20],[140,37],[137,40],[0,40]]);
turn('Middle reflector',1,[[0,35],[187,35],[188,35.5],[188,37],[184,53],[180,55],[0,55]]);
turn('Upper reflector',2,[[0,50],[241,50],[242,50.5],[242,52],[235,65],[229,72],[220,76],[0,76]]);
turn('Wide dished shade',0,[[0,68],[222,68],[280,67],[349,67],[350,67.5],[350,68.4],[349,69],
  [319,76.5],[287,83.5],[253,90],[218,95.5],[183,100],[148,103.5],[108,106],[0,106]]);
turn('Rolled shoulder',0,[[0,101],[149,101],[151,120],[150.6,121.5],[149,122],[0,122]]);
turn('Stepped collar',1,[[0,121],[132,121],[132,131],[131,132],[77,134],[0,134]]);
turn('Cylindrical housing',0,[[0,133],[77,133],[70,134],[66,136],[63,139],[62,143],[62,277],
  [61.6,279],[60,280],[0,280]]);
turn('Suspension cable',4,[[0,280],[4,280],[4,859],[0,859]],32);
turn('Cable grip',4,[[0,852],[7,852],[8,853],[8,860],[0,860]],48);
turn('Ceiling cup',0,[[0,858],[46,858],[49,859],[50,861],[50,880],[0,880]],80);

function bounds(parts){
  const points=parts.flatMap(m=>m.pos);
  return [0,1,2].map(i=>Math.round(1000*(Math.max(...points.map(p=>p[i]))-Math.min(...points.map(p=>p[i])))));
}
assert.deepEqual(bounds(meshes.slice(0,8)),[700,280,700]);
assert.deepEqual(bounds(meshes),[700,880,700]);
const glb=encodeGlb(def,meshes,materials,[]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=path.join(out,file);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data),file);
  else {fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,data);}
}
console.log(id,glb.length,def.sha256);
