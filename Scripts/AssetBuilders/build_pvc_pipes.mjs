// Grey PVC drain pipes hung below the ceiling: a 1 m straight length, socketed elbows and a hanger,
// for each nominal size in `sizes`. Writes the whole homeform-plumbing pack (models, source, catalog).
// Every piece is a profile swept round a centre line, so a new size is one more row in `sizes`.
// The pieces of one size share a centre line `centre` below the ceiling, so they line up when placed.
// Usage: node Scripts/AssetBuilders/build_pvc_pipes.mjs [--check]
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';

const dir=new URL('../../SourceAssets/model-packs/plumbing/',import.meta.url);
const pack={format:'homeform-model-pack-v1',id:'homeform-plumbing',version:'1.0.0',name:'Homeform · 水電管線'};
const centre=.2; // centre line below the ceiling, metres
// Millimetres. od: pipe outer diameter. wall: pipe wall. socket: insertion depth of a fitting.
// shell: fitting wall. bend: centre-line radius of an elbow.
const sizes=[
  {tag:'2in',label:'2 吋',od:60,wall:3,socket:28,shell:4,bend:45},
  {tag:'4in',label:'4 吋',od:114,wall:4.5,socket:50,shell:5.5,bend:80}
];
const materials=[
  {name:'Grey PVC',pbrMetallicRoughness:{baseColorFactor:[.31,.33,.34,1],metallicFactor:0,roughnessFactor:.5}},
  {name:'Galvanised steel',pbrMetallicRoughness:{baseColorFactor:[.62,.63,.64,1],metallicFactor:1,roughnessFactor:.42}}
];
const reference='Taiwan grey PVC pipe, nominal sizes after CNS 1298. No manufacturer drawing was available.';
const accuracy='Outer diameters are the nominal standard ones; wall, socket depth, bend radius and hanger are estimated';

const {sin,cos,PI,hypot,ceil,max,min}=Math;
// A centre line in the a-b plane: straight `l1` along +a, an arc of `radius` turning by `angle` towards +b, straight `l2`.
function line(l1,radius=1,angle=0,l2=0){
  const arc=radius*angle;
  return {l1,arc,length:l1+arc+l2,at(s){
    const t=min(max((s-l1)/radius,0),angle), d=s<l1?s-l1:max(s-l1-arc,0);
    return {c:[l1+radius*sin(t)+d*cos(t),radius*(1-cos(t))+d*sin(t)],t:[cos(t),sin(t)]};
  }};
}
// Sweeps a closed (station along the line, radius) profile round the line. Each edge of the profile
// gets its own rings so the corners stay sharp. `place` maps (a, b, c) to model space in metres.
function sweep(mesh,path,profile,place,{around=48,perArc=12,closed=true}={}){
  for(let k=0;k<profile.length-(closed?0:1);k++){
    const [s0,r0]=profile[k],[s1,r1]=profile[(k+1)%profile.length];
    const ds=s1-s0,dr=r1-r0,len=hypot(ds,dr),nr=ds/len,na=-dr/len;
    const inArc=max(0,min(max(s0,s1),path.l1+path.arc)-max(min(s0,s1),path.l1));
    const steps=path.arc?max(1,ceil(inArc/path.arc*perArc)):1;
    let previous;
    for(let i=0;i<=steps;i++){
      const f=i/steps,s=s0+ds*f,r=r0+dr*f,{c,t}=path.at(s);
      const ring=[];
      for(let j=0;j<=around;j++){
        const b=2*PI*j/around,u=[-t[1]*cos(b),t[0]*cos(b),sin(b)];
        ring.push(mesh.pos.length);
        mesh.pos.push(place([c[0]+r*u[0],c[1]+r*u[1],r*u[2]]));
        mesh.norm.push(place([nr*u[0]+na*t[0],nr*u[1]+na*t[1],nr*u[2]],true));
        mesh.uv.push([s/1000,j/around]);
      }
      if(previous)for(let j=0;j<around;j++)mesh.ind.push(previous[j],previous[j+1],ring[j],ring[j],previous[j+1],ring[j+1]);
      previous=ring;
    }
  }
}
const part=(name,material)=>({name,material,pos:[],norm:[],uv:[],ind:[]});
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
// Moves the origin to the bottom centre, turns every triangle to face along its normals and drops the
// zero-area ones at the axis of solid rods. Returns [width, height, depth] and the offset applied.
function settle(meshes){
  const all=meshes.flatMap(m=>m.pos),lo=[0,1,2].map(i=>min(...all.map(p=>p[i]))),hi=[0,1,2].map(i=>max(...all.map(p=>p[i])));
  const shift=[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2];
  for(const m of meshes){
    m.pos=m.pos.map(p=>sub(p,shift));
    const kept=[];
    for(let i=0;i<m.ind.length;i+=3){
      const [a,b,c]=m.ind.slice(i,i+3),face=cross(sub(m.pos[b],m.pos[a]),sub(m.pos[c],m.pos[a]));
      if(hypot(...face)<1e-12)continue;
      const facing=dot(face,[0,1,2].map(n=>m.norm[a][n]+m.norm[b][n]+m.norm[c][n]));
      kept.push(a,...(facing<0?[c,b]:[b,c]));
    }
    m.ind=kept;
  }
  return {dimensions:hi.map((v,i)=>+(v-lo[i]).toFixed(4)),shift};
}
const round=v=>v.map(n=>+n.toFixed(4)+0);

const models=[];
function add(id,name,meshes,properties,construction,ports=[]){
  const {dimensions,shift}=settle(meshes);
  if(ports.length)properties.ports=ports.map(p=>({...p,position_m:round(sub(p.position_m,shift)),direction:round(p.direction)}));
  const def={id,name,file:'models/'+id+'.glb',dimensions_m:dimensions,properties:{type:'object',can_sit:false,...properties},accuracy,reference,construction};
  const glb=encodeGlb(def,meshes,materials,[]);
  assert(glb.readUInt32LE(8)===glb.length);
  def.sha256=createHash('sha256').update(glb).digest('hex');
  models.push({def,glb,triangles:meshes.reduce((n,m)=>n+m.ind.length/3,0)});
}
const mm=v=>v/1000;
const flat=([a,b,c],direction)=>[mm(a),mm(c),mm(b)].map(v=>direction?v*1000:v);   // elbow lying level: b is +Z
const rising=([a,b,c],direction)=>[mm(a),mm(b),mm(c)].map(v=>direction?v*1000:v); // elbow turning up: b is +Y

for(const z of sizes){
  const ro=z.od/2,ri=ro-z.wall,so=ro+z.shell,bo=ri+z.shell,lip=1,taper=so-bo;
  const about={nominal:z.label,pipe_outer_diameter_mm:z.od,pipe_wall_mm:z.wall};
  const offset=top=>+(centre-mm(top)).toFixed(4);

  // Straight length, along the width so that changing the width in the application changes its length.
  const pipe=part('Pipe',0),run=line(1000);
  sweep(pipe,run,[[0,ri],[0,ro],[1000,ro],[1000,ri]],rising);
  add(`pvc-drain-pipe-${z.tag}-100`,`灰色 PVC 排水管 ${z.label} · 100 cm`,[pipe],{ceiling_offset_m:offset(ro)},about,
    [-1,1].map(side=>({kind:'spigot',nominal:z.label,position_m:[side<0?0:1,0,0],direction:[side,0,0]})));

  for(const [slug,title,degrees,place] of [['90','彎頭 90 度',90,flat],['90-up','彎頭 90 度向上',90,rising],['45','彎頭 45 度',45,flat]]){
    const path=line(z.socket,z.bend,degrees*PI/180,z.socket),S=path.length,L=z.socket,elbow=part('Elbow',0);
    sweep(elbow,path,[[0,ro],[0,so-lip],[lip,so],[L,so],[L+taper,bo],[S-L-taper,bo],[S-L,so],[S-lip,so],[S,so-lip],[S,ro],
      [S-L,ro],[S-L,ri],[L,ri],[L,ro]],place);
    const ends=[[0,-1],[S,1]].map(([s,out])=>{
      const {c,t}=path.at(s);
      return {kind:'socket',nominal:z.label,socket_depth_m:mm(L),position_m:place([...c,0]),direction:place([t[0]*out,t[1]*out,0],true)};
    });
    add(`pvc-drain-elbow-${slug}-${z.tag}`,`灰色 PVC 排水${title} · ${z.label}`,[elbow],
      {ceiling_offset_m:offset(place===rising?path.at(S).c[1]:so)},
      {...about,angle_degrees:degrees,socket_depth_mm:L,socket_outer_diameter_mm:2*so,bend_radius_mm:z.bend},ends);
  }

  // Hanger: ceiling plate, threaded rod, nut and a band round the pipe. The pipe axis runs along the width.
  const band=part('Band',1),rod=part('Rod',1),inner=ro+.5,outer=inner+3,width=30,top=centre*1000;
  sweep(band,line(width),[[0,inner],[0,outer],[width,outer],[width,inner]],([a,b,c],d)=>rising([a-(d?0:width/2),b,c],d));
  const upright=(from)=>([a,b,c],d)=>rising([b,a+(d?0:from),c],d);
  const solid=(mesh,from,to,radius,around)=>sweep(mesh,line(to-from),[[0,0],[0,radius],[to-from,radius],[to-from,0]],upright(from),{around,closed:false});
  solid(rod,outer,top,4.75,16);
  solid(rod,outer,outer+8,8.5,6);
  solid(rod,top-3,top,20,32);
  add(`pvc-pipe-hanger-${z.tag}`,`鍍鋅吊架 · ${z.label}管用`,[band,rod],{ceiling_offset_m:0},
    {...about,rod_diameter_mm:9.5,band_width_mm:width,band_thickness_mm:3,pipe_centre_below_ceiling_m:centre});
}

const catalog={...pack,models:models.map(m=>({...m.def,pack_id:pack.id}))};
const files=[['catalog.json',Buffer.from(JSON.stringify(catalog,null,2)+'\n')],
  ...models.flatMap(({def,glb})=>[[def.file,glb],['source/'+def.id+'.json',Buffer.from(JSON.stringify({...def,pack_id:pack.id},null,2)+'\n')]])];
for(const [file,data] of files){
  const dest=new URL(file,dir);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data),file);
  else{fs.mkdirSync(new URL('.',dest),{recursive:true});fs.writeFileSync(dest,data);}
}
for(const {def,triangles} of models)console.log(def.id,def.dimensions_m,'offset',def.properties.ceiling_offset_m,triangles,'triangles');
