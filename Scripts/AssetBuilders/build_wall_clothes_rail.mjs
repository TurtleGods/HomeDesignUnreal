import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';

const assets = new URL('../../SourceAssets/', import.meta.url);
const dir = new URL('model-packs/lounge/', assets);
const id = 'white-wall-clothes-rail-120';
const def = {
  id, name:'白色壁掛衣桿 120 cm', file:'models/'+id+'.glb',
  dimensions_m:[1.2,.05,.09], properties:{type:'object',can_sit:false,default_elevation_m:1.65,
    can_hang_clothes:true,rail_length_ratio:111/120,rail_height_ratio:1,rail_depth_ratio:8.5/9,rail_angle_degrees:0},
  accuracy:'visual approximation',
  reference:'User photographs. Width includes both plates. Projection measured to outer face.',
  construction:{rod_diameter_mm:10,plate_diameter_mm:50,mount_spacing_mm:1150,
    plate_thickness_mm:3,bend_radius_mm:20,holes_per_plate:3,hole_diameter_mm:5}
};
const frame = fs.readFileSync(new URL('model-packs/lounge/models/wall-storage-steel-frame-120.glb',assets));
const white = JSON.parse(frame.subarray(20,20+frame.readUInt32LE(12))).materials
  .find(m=>m.name==='White powder coated steel');
assert(white);

const {sin,cos,PI} = Math;
const circle = 2*PI;
const samples = (n,f)=>Array.from({length:n},(_,i)=>f(i));
const m = {name:'Bent rail and mounting plates',material:0,pos:[],norm:[],uv:[],ind:[]};
// Millimetres, Y up. Wall at depth zero, GLB origin at bottom centre.
function vertex(x,y,z,n){
  m.pos.push([x/1000,(y+25)/1000,(z-45)/1000]);
  m.norm.push(n);
  m.uv.push([(x+600+z)/1000,(y+25+z)/1000]);
  return m.pos.length-1;
}
function join(a,b){
  assert.equal(a.length,b.length);
  a.forEach((p,i)=>{
    const j=(i+1)%a.length;
    m.ind.push(p,a[j],b[i], b[i],a[j],b[j]);
  });
}
let previous;
function section(x,z,a){
  const ring=samples(48,i=>{
    const b=circle*i/48, n=[cos(a)*cos(b),sin(b),-sin(a)*cos(b)];
    return vertex(x+5*n[0],5*n[1],z+5*n[2],n);
  });
  if(previous) join(previous,ring);
  previous=ring;
}
section(-575,3,0);
for(const side of [-1,1]){
  for(let i=0;i<=24;i++){
    const a=(i+(side===1?24:0))*PI/48;
    section(side*555-20*cos(a),65+20*sin(a),a);
  }
}
section(575,3,PI);

for(const cx of [-575,575]){
  const rim=(r,z,angle)=>samples(96,i=>{
    const t=circle*i/96;
    return vertex(cx+r*cos(t),r*sin(t),z,[cos(angle)*cos(t),cos(angle)*sin(t),sin(angle)]);
  });
  let edge=rim(24.5,0,-PI/2);
  for(const [r,z,a] of [[24.85,.15,-PI/4],[25,.5,0],[25,2.5,0],[24.85,2.85,PI/4],[24.5,3,PI/2]]){
    const next=rim(r,z,a);
    join(edge,next);
    edge=next;
  }
  const centre=vertex(cx,0,0,[0,0,-1]);
  const disc=samples(48,i=>vertex(cx+5*cos(circle*i/48),5*sin(circle*i/48),0,[0,0,-1]));
  disc.forEach((p,i)=>m.ind.push(centre,disc[(i+1)%48],p));

  // Each 120 degree sector wraps around one through-hole. Share its
  // inner arc with the rod on the front and the flat disc on the back.
  for(let k=0;k<3;k++){
    const t=k*circle/3+(cx<0?PI:0), hx=17.5*cos(t), hy=17.5*sin(t);
    const polar=(r,a)=>[r*cos(a),r*sin(a)];
    const boundary=[
      ...samples(32,i=>polar(24.5,t-PI/3+i*circle/96)),
      ...samples(6,i=>polar(24.5-3.25*i,t+PI/3)),
      ...samples(16,i=>polar(5,t+PI/3-i*circle/48)),
      ...samples(6,i=>polar(5+3.25*i,t-PI/3))
    ];
    const rays=boundary.map(([x,y])=>Math.atan2(y-hy,x-hx));
    function bore(r,z,a){
      return rays.map(b=>vertex(cx+hx+r*cos(b),hy+r*sin(b),z,
        [-cos(a)*cos(b),-cos(a)*sin(b),sin(a)]));
    }
    const face=(z,s)=>boundary.map(([x,y])=>vertex(cx+x,y,z,[0,0,s]));
    join(face(3,1),bore(3,3,PI/2));
    join(bore(3,3,PI/4),bore(2.5,2.5,PI/4));
    join(bore(2.5,2.5,0),bore(2.5,0,0));
    join(bore(2.5,0,-PI/2),face(0,-1));
  }
}
const glb=encodeGlb(def,[m],[white],[]);
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=new URL(file,dir);
  if(process.argv.includes('--check')) assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
}
console.log(id,m.ind.length/3,'triangles');
