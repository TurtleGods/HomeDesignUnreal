import fs from 'node:fs';
import {makeCushion} from './upholstery.mjs';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {tile,meshes,welt,fabric,save,hash} from './sofa_weave.mjs';
const {abs,sin,cos,exp,PI}=Math;
const wide=process.argv.includes('--288');
const upholstery=wide?'ink-green-weave':process.argv.includes('--olive')?'olive-weave':
  process.argv.includes('--yellow')?'plain-yellow':process.argv.includes('--wheat')?'wheat-brown':null;
const cushion=makeCushion.bind(null,meshes,tile);
const bell=x=>exp(-x*x);

// Two or three seat modules, with a usable depth from -165 to +495 mm.
// The shoulder and rear panels swell outwards above a tucked-in foot.
for(const side of [-1,1]){
  const tag=side<0?'Left ':'Right ';
  const offset=wide?480:0;
  const seat=cushion(tag+'seat',0,side,[offset-1,9,-262],[wide?1230:upholstery?888:894,420,495],
    upholstery?[[19,41],[15,78],[45,54]]:[[23,34],[20,61],[50,40]],([x,y,z],u,v,w)=>[
      x+10*u*sin(v*PI)+8*u*v,
      y+v*((upholstery?23:34)*sin(u*PI)*sin(w*PI)+16*sin(PI*u)+10*sin(PI*w)),
      z+9*w*sin(u*PI)*sin(v*PI)+2*w*bell((v-.1)/.12)*cos(65*u)
    ],[36,24,36]);
  welt(tag+'seat edging',0,seat,-.536,.0027);
  const back=cushion(tag+'backrest',1,side,[offset-4,9,-495],[wide?1360:1042,762,-165],
    [[16,112],[42,128],[129,144]],([x,y,z],u,v,w)=>[
      x+(wide?26:54)*u*v+(wide?20*u*sin(PI*v):upholstery?56*u*sin(PI*v):0),
      y+v*(9*bell(u/.065)-8*sin(PI*u)+5*sin(PI*w)),
      z-(upholstery?96:64)*v+(2*w-1)*(66*sin(PI*v)+20*sin(PI*u)*sin(PI*v))
    ],[40,40,24]);
  welt(tag+'back welt',1,back,-.52,.0038);
  const arm=cushion(tag+'arm',2,side,[wide?1180:upholstery?774:776,9,upholstery?-489:-449],[wide?1440:1150,766,upholstery?487:456],
    upholstery?[[132,141],[34,172],[148,38]]:[[172,183],[62,118],[126,60]],([x,y,z],u,v,w)=>{
      const ridge=bell((u-.5)/.12);
      const gathers=2.6*sin(112*v+9*u)*bell((v-.88)/.14)*w**7;
      if(upholstery){
        // Taper both ends of the arm into the raised cord, bow out at shoulder height.
        const swell=sin(PI*v**1.26);
        return [
          x+(wide?36:91)*v+(2*u-1)*((wide?44:81)*swell+14*sin(PI*w)),
          y+v*(13*w**9*ridge+6*ridge-6*sin(PI*w)),
          z+20*v-(1-w)*(132*swell+68*v)+w*(11*ridge+gathers*.45)
        ];
      }
      return [
        x+102*v+(2*u-1)*(93*sin(PI*v)+12*sin(PI*w)),
        y+v*(22*w**7*ridge+8*ridge-10*sin(PI*w)),
        z+48*v-105*(1-w)*sin(PI*v)+w*(13*ridge+gathers)
      ];
    },[32,48,40]);
  if(upholstery){
    // Measure from the centre lines of the fitted panels to avoid corner shear.
    const {pos,uv}=meshes.at(-1);
    const steps=[32,48,40];
    let start=0;
    for(let face=0;face<6;face++){
      const axis=Math.floor(face/2),nx=steps[(axis+1)%3],ny=steps[(axis+2)%3];
      for(let channel=0;channel<2;channel++){
        const count=channel?ny:nx, stride=channel?nx+1:1;
        for(let line=0;line<=(channel?nx:ny);line++){
          const centre=start+line*(channel?1:nx+1)+stride*count/2;
          uv[centre][channel]=0;
          for(const sign of [-1,1])for(let d=1;d<=count/2;d++){
            const k=centre+sign*d*stride,prev=k-sign*stride;
            const distance=Math.hypot(...pos[k].map((c,i)=>c-pos[prev][i]));
            uv[k][channel]=uv[prev][channel]+sign*distance*1000/tile;
          }
        }
      }
      start+=(nx+1)*(ny+1);
    }
    assert.equal(start,pos.length);
  }
  welt(tag+'arm welt',2,arm,0,upholstery ? .0045 : .006);
  cushion(tag+'recessed foot',0,side,[20,0,-340],[wide?1260:917,26,348],
    [[10,10],[6,6],[10,10]],p=>p,[8,8,8]);
}
if(wide){
  // The middle module spans both seams, with a cord on either edge.
  const seat=cushion('Centre seat',0,1,[-479,9,-262],[479,420,495],
    [[19,19],[15,78],[45,54]],([x,y,z],u,v,w)=>[
      x,y+v*(23*sin(u*PI)*sin(w*PI)+16*sin(PI*u)+10*sin(PI*w)),
      z+9*w*sin(u*PI)*sin(v*PI)
    ],[40,24,36]);
  const back=cushion('Centre back',1,1,[-478,9,-495],[478,762,-165],
    [[16,16],[42,128],[129,144]],([x,y,z],u,v,w)=>[
      x,y+v*(9*bell(Math.min(u,1-u)/.065)-8*sin(PI*u)+5*sin(PI*w)),
      z-96*v+(2*w-1)*(66+20*sin(PI*u))*sin(PI*v)
    ],[40,40,24]);
  for(const edge of [-1,1]){
    welt('Centre seat '+edge,0,seat,edge*.536,.0027);
    welt('Centre back '+edge,1,back,edge*.52,.0038);
  }
}
// Keep the outermost cord inside the specified overall height.
const top=Math.max(...meshes.map(m=>Math.max(...m.pos.map(p=>p[1]))));
for(const m of meshes)if(m.material===2)for(const p of m.pos)p[1]*=.77/top;

const baseId='piped-sofa-230';
function upholsteryFabric(){
  const dir=new URL('../../SourceAssets/material-packs/fabrics/'+upholstery+'/',import.meta.url);
  const entry=JSON.parse(fs.readFileSync(new URL('material.json',dir)));
  const images=[entry.Color,entry.Normal,entry.Roughness].map(file=>{
    const data=fs.readFileSync(new URL(file,dir));
    assert(hash(data)===entry.Sha256[file] && data.readUInt32BE(16)===1920 && data.readUInt32BE(20)===1080);
    return data;
  });
  return {entry,images};
}
for(const green of upholstery?[false]:[false,true]){
  const {entry,images}=wide?fabric(true):upholstery?upholsteryFabric():fabric(green);
  const materials=['座墊','靠背','扶手'].map(part=>({name:entry.Name+'・'+part,
    pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
    normalTexture:{index:1}}));
  const id=wide?'ink-green-weave-sofa-288':upholstery?upholstery+'-sofa-230':green?baseId+'-'+entry.Id:baseId;
  const def={id,name:(wide?'三人座沙發 288 cm · ':'三人座沙發 230 cm · ')+entry.Name,file:'models/'+id+'.glb',dimensions_m:[wide?2.88:2.3,.77,.99],
    properties:{type:'sofa',can_sit:true,seat_count:3,seat_height_ratio:42/77,seat_depth_ratio:66/99,
      seat_width_ratio:wide?240/288:174/230,seat_back_ratio:-16.5/99},
    accuracy:'visual approximation',reference:'User photographs. Estimated seat height and width.',
    construction:{seats:3,seat_modules:wide?3:2,seat_depth_mm:660,seat_height_mm:420,front:'+Z',
      fabric:entry.Id,repeat_mm:tile}};
  const glb=encodeGlb(def,meshes,materials,images,[entry.Name,entry.Name+' NormalGL',entry.Name+' ORM']);
  const doc=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
  const bounds=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
  def.dimensions_m.forEach((size,k)=>{
    const lo=Math.min(...bounds.map(b=>b.min[k])),hi=Math.max(...bounds.map(b=>b.max[k]));
    assert(abs(hi-lo-size)<1e-6&&abs(lo+(k===1?0:size/2))<1e-6,[k,lo,hi].join(','));
  });
  def.sha256=hash(glb);
  save(def.file,glb);
  save('source/'+id+'.json',JSON.stringify(def,null,2)+'\n');
  if(upholstery){
    const catalog=JSON.parse(fs.readFileSync(new URL('../../SourceAssets/model-packs/sofa/catalog.json',import.meta.url)));
    const index=catalog.models.findIndex(model=>model.id===id);
    if(index<0)catalog.models.push(def);
    else catalog.models[index]=def;
    save('catalog.json',JSON.stringify(catalog,null,2)+'\n');
  }
  console.log(def.name,entry.Name,glb.length);
}
