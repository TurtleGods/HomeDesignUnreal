import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';

const pack=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
const id='white-deep-clothes-rail-60';
const def={
  id,name:'白色深型壁掛衣桿 60 cm',file:'models/'+id+'.glb',
  dimensions_m:[.6,.16,.26],properties:{type:'object',can_sit:false,default_elevation_m:1.65,
    can_hang_clothes:true,rail_length_ratio:52.8/60,rail_height_ratio:1,rail_depth_ratio:25.05/26,rail_angle_degrees:0},
  accuracy:'visual approximation',
  reference:'Photo at minimum width. Tube sizes, bends and fastener positions estimated.',
  construction:{minimum_width_mm:600,static_width:true,arm_diameter_mm:16,
    sleeve_diameter_mm:19,wall_bend_radius_mm:48,front_bend_radius_mm:28}
};
const frame=fs.readFileSync(new URL('models/wall-storage-steel-frame-120.glb',pack));
const palette=JSON.parse(frame.subarray(20,20+frame.readUInt32LE(12))).materials;
const materials=[palette[0],palette[2],palette[3]];
assert.equal(materials[0].name,'White powder coated steel');
const meshes=[];
const {PI,cos,sin}=Math;
const steps=48;
// Sweep from the wall up to the front sleeve. Coordinates in mm, wall at Z=-130.
for(const side of [-1,1]){
  const m={name:side<0?'Left support':'Right support',material:0,pos:[],norm:[],uv:[],ind:[]};
  meshes.push(m);
  function ring(x,y,z,u,v){
    const start=m.pos.length;
    for(let i=0;i<steps;i++){
      const a=2*PI*i/steps;
      const n=u.map((c,j)=>c*cos(a)+v[j]*sin(a));
      m.pos.push([x,y,z].map((c,j)=>(c+8*n[j])/1000));
      m.norm.push(n);
      m.uv.push([i/steps,start/(steps*42)]);
      if(start){
        const p=start+i,q=start+(i+1)%steps;
        m.ind.push(p-steps,q-steps,p,q-steps,q,p);
      }
    }
  }
  function back(a,y){
    ring(side*292,y,-74-48*cos(a),[1,0,0],[0,sin(a),-cos(a)]);
  }
  back(0,0);
  for(let i=0;i<=24;i++){
    const a=PI*i/48;
    back(a,102.5+48*sin(a));
  }
  for(let i=0;i<=16;i++){
    const a=PI*i/32;
    ring(side*(264+28*cos(a)),150.5,92.5+28*sin(a),[cos(a),0,side*sin(a)],[0,1,0]);
  }
  ring(side*(side<0?249:155),150.5,120.5,[0,0,side],[0,1,0]);
  for(const end of [true,false]){
    const offset=end?m.pos.length-steps:0;
    const k=m.pos.length;
    for(let i=0;i<steps;i++){
      m.pos.push(m.pos[offset+i]);
      m.norm.push(end?[-side,0,0]:[0,-1,0]);
      m.uv.push([cos(2*PI*i/steps),sin(2*PI*i/steps)]);
      if(i>=2)m.ind.push(k,...(end?[k+i-1,k+i]:[k+i,k+i-1]));
    }
  }
}

// Hollow sleeve with rolled edges, two small underside retaining buttons.
turn(meshes,'Sliding sleeve',0,[[8,-264],[9,-264],[9.5,-263.5],[9.5,172],[9,172.5],[8,172.5],[8,-264]],64);
const sleeve=meshes.at(-1);
sleeve.pos=sleeve.pos.map(([x,y,z])=>[y,.1505-x,.1205+z]);
sleeve.norm=sleeve.norm.map(([x,y,z])=>[y,-x,z]);
for(const x of [.044,.14]){
  turn(meshes,'Retaining button',1,[[0,138],[2,138],[3,139],[3,142],[0,142]],24);
  const pin=meshes.at(-1);
  pin.pos=pin.pos.map(([a,b,c])=>[a+x,b,c+.1205]);
}
for(const x of [-.292,.292])for(const y of [.021,.081]){
  function fastener(name,material,profile){
    turn(meshes,name,material,profile,32);
    const part=meshes.at(-1);
    part.pos=part.pos.map(([a,b,c])=>[x+a,y-c,b]);
    part.norm=part.norm.map(([a,b,c])=>[a,-c,b]);
  }
  fastener('Mounting screw',1,[[0,-116],[4,-116],[4,-114],[3.4,-113],[2,-113],[2,-115],[0,-115]]);
  fastener('Socket',2,[[0,-115.5],[2.1,-115.5],[2.1,-114.5],[0,-114.5]]);
}
const glb=encodeGlb(def,meshes,materials,[]);
def.sha256=createHash('sha256').update(glb).digest('hex');
const json=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
const bounds=json.meshes.map(m=>json.accessors[m.primitives[0].attributes.POSITION]);
def.dimensions_m.forEach((size,i)=>{
  const lo=Math.min(...bounds.map(b=>b.min[i])),hi=Math.max(...bounds.map(b=>b.max[i]));
  assert(Math.abs(hi-lo-size)<1e-6 && Math.abs(lo+(i===1?0:size/2))<1e-6);
});
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=new URL(file,pack);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
}
console.log(def.name,glb.length);
