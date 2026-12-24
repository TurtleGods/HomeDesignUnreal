import fs from 'node:fs';
import assert from 'node:assert/strict';
import {corduroy} from './corduroy.mjs';
import {makeCushion} from './upholstery.mjs';
import {encodeGlb,png} from './furniture_assets.mjs';
import {meshes,tile,hash,save,welt} from './sofa_weave.mjs';

const read=path=>JSON.parse(fs.readFileSync(new URL(path,import.meta.url),'utf8'));
const {fabric,depth,height,seatDepth,seatHeight,baseHeight,models}=read('modular_sofas.json');
const catalog=read('../../SourceAssets/model-packs/sofa/catalog.json');
const N=1024;
const {color,normal,rough}=corduroy(N,fabric.ribs,fabric.linearRGB);
const orm=Buffer.from(rough);
for(let i=0;i<orm.length;i+=3){orm[i]=255;orm[i+2]=0;}
const entry={Id:fabric.id,Name:fabric.name,DefaultSize:tile/1000,DefaultHeight:tile/1000,
  NormalDepth:1,RoughnessScale:1,MirrorRepeat:false,SampleRegion:[0,0,1,1],Sha256:{},
  Source:'Procedural corduroy based on user photographs.'};
const dir='fabrics/'+fabric.id+'/';
const images=[color,normal,orm].map(b=>png(N,N,b));
for(const [i,key] of ['Color','Normal','Roughness'].entries()){
  const file=fabric.id+'_'+(i===1?'NormalGL':key)+'.png';
  const data=i===2?png(N,N,rough):images[i];
  entry[key]=file;entry.Sha256[file]=hash(data);save(dir+file,data);
}
const json=obj=>JSON.stringify(obj,null,2)+'\n';
save(dir+'material.json',json(entry));
const materials=['座墊','靠背','底座','扶手'].map(part=>({name:fabric.name+'・'+part,
  pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
  normalTexture:{index:1}}));
materials.push({name:'Black glides',pbrMetallicRoughness:{baseColorFactor:[.01,.01,.01,1],metallicFactor:0,roughnessFactor:.6}});
const wave=v=>Math.sin(v*Math.PI);
function panel(name,slot,lo,hi,radii){
  const steps=[32,24,32];
  const seat=slot===0,band=slot===2;
  const face=makeCushion(meshes,tile,name,slot,1,lo,hi,radii,([x,y,z],u,v,w)=>[
    x+(2*u-1)*(band?2:6)*wave(v)*wave(w),
    y+v*(seat?24:band?1:7)*wave(u)*wave(w),
    z+(2*w-1)*(band?2:6)*wave(u)*wave(v)
  ],steps);
  // Rotate arc-length UVs to run the pile fore/aft on top, sideways on the
  // seat bands and vertically on the exposed back and arm panels.
  const m=meshes.at(-1);
  let start=0;
  for(let axis=0;axis<3;axis++){
    const end=start+2*(steps[(axis+1)%3]+1)*(steps[(axis+2)%3]+1);
    const rotate=axis===1 || (axis===0 ? !(seat||band) : seat||band);
    if(rotate)for(let i=start;i<end;i++)m.uv[i]=[m.uv[i][1],-m.uv[i][0]];
    start=end;
  }
  assert.equal(start,m.pos.length);
  return face;
}
function feet(x,z){
  makeCushion(meshes,tile,'Glide '+x+' '+z,4,1,[x-22,0,z-22],[x+22,17,z+22],
    [[20,20],[4,4],[20,20]],p=>p,[8,8,8]);
}
const front=depth/2,back=front-seatDepth;
for(const {id,name,width,arm,modules,seats} of models){
  meshes.length=0;
  const clear=width-2*arm,span=clear/modules;
  for(let i=0;i<modules;i++){
    const x=i*span-clear/2,l=x+(i?1:0),r=x+span-(i<modules-1?1:0);
    panel('Base '+i,2,[l,13,back-3],[r,baseHeight,front],[[14,14],[12,12],[14,14]]);
    const seat=panel('Seat '+i,0,[l,baseHeight,back],[r,seatHeight,front],[[24,24],[15,45],[22,42]]);
    welt('Seat seam '+i,0,([v,u,w])=>seat([u,v,w]),.74,.0016,[0,1,0]);
    panel('Back '+i,1,[l,13,-front],[r,height,back],[[22,22],[14,38],[34,36]]);
    for(const a of [l+56,r-56])for(const z of [-front+65,front-65])feet(a,z);
  }
  if(arm)for(const side of [-1,1]){
    const x=side*(width-arm)/2;
    panel('Arm '+side,3,[x-arm/2,13,-front],[x+arm/2,height,front],[[22,22],[14,35],[25,28]]);
    for(const z of [-front+65,front-65])feet(x,z);
  }
  const def={id,name:name+' · '+fabric.name,file:'models/'+id+'.glb',dimensions_m:[width,height,depth].map(v=>v/1000),
    properties:{type:'sofa',can_sit:true,seat_count:seats,seat_height_ratio:seatHeight/height,
      seat_width_ratio:clear/width,seat_depth_ratio:seatDepth/depth,seat_back_ratio:back/depth},
    accuracy:'visual approximation',reference:'User dimensions and photographs. Fixed seats.',
    construction:{seat_modules:modules,seat_width_mm:clear,seat_depth_mm:seatDepth,seat_height_mm:seatHeight,
      arm_width_mm:arm,fabric:fabric.id,repeat_mm:tile,front:'+Z'}};
  for(const m of meshes)assert(m.norm.flat().every(Number.isFinite));
  def.dimensions_m.forEach((size,k)=>{
    const lo=Math.min(...meshes.map(m=>Math.min(...m.pos.map(p=>p[k]))));
    const hi=Math.max(...meshes.map(m=>Math.max(...m.pos.map(p=>p[k]))));
    assert(Math.abs(hi-lo-size)<1e-6 && Math.abs(lo+(k===1?0:size/2))<1e-6,[id,k,lo,hi].join());
  });
  const glb=encodeGlb(def,meshes,materials,images,[entry.Name,entry.Name+' NormalGL',entry.Name+' ORM']);
  def.sha256=hash(glb);
  save(def.file,glb);save('source/'+id+'.json',json(def));
  const index=catalog.models.findIndex(m=>m.id===id);
  catalog.models[index<0?catalog.models.length:index]=def;
  console.log(def.name,def.dimensions_m,glb.length);
}
save('catalog.json',json(catalog));
