import {makeCushion} from './upholstery.mjs';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {tile,meshes,welt,fabric,save,hash} from './sofa_weave.mjs';
const {abs,sin,cos,exp,PI}=Math;
const cushion=makeCushion.bind(null,meshes,tile);
const bell=x=>exp(-x*x);

// Two wide seat modules, with a usable depth from -165 to +495 mm.
// The shoulder and rear panels swell outwards above a tucked-in foot.
for(const side of [-1,1]){
  const tag=side<0?'Left ':'Right ';
  const seat=cushion(tag+'seat',0,side,[-1,9,-262],[894,420,495],
    [[23,34],[20,61],[50,40]],([x,y,z],u,v,w)=>[
      x+10*u*sin(v*PI)+8*u*v,
      y+v*(34*sin(u*PI)*sin(w*PI)+16*sin(PI*u)+10*sin(PI*w)),
      z+9*w*sin(u*PI)*sin(v*PI)+2*w*bell((v-.1)/.12)*cos(65*u)
    ],[36,24,36]);
  welt(tag+'seat edging',0,seat,-.536,.0027);
  const back=cushion(tag+'backrest',1,side,[-4,9,-495],[1042,762,-165],
    [[16,112],[42,128],[129,144]],([x,y,z],u,v,w)=>[
      x+54*u*v,
      y+v*(9*bell(u/.065)-8*sin(PI*u)+5*sin(PI*w)),
      z-64*v+(2*w-1)*(66*sin(PI*v)+20*sin(PI*u)*sin(PI*v))
    ],[40,40,24]);
  welt(tag+'back welt',1,back,-.52,.0038);
  const arm=cushion(tag+'arm',2,side,[776,9,-449],[1150,766,456],
    [[172,183],[62,118],[126,60]],([x,y,z],u,v,w)=>{
      const ridge=bell((u-.5)/.12);
      const gathers=2.6*sin(112*v+9*u)*bell((v-.88)/.14)*w**7;
      return [
        x+102*v+(2*u-1)*(93*sin(PI*v)+12*sin(PI*w)),
        y+v*(22*w**7*ridge+8*ridge-10*sin(PI*w)),
        z+48*v-105*(1-w)*sin(PI*v)+w*(13*ridge+gathers)
      ];
    },[32,48,40]);
  welt(tag+'arm welt',2,arm,0,.006);
  cushion(tag+'recessed foot',0,side,[20,0,-340],[917,26,348],
    [[10,10],[6,6],[10,10]],p=>p,[8,8,8]);
}
// Keep the outermost cord inside the specified overall height.
const top=Math.max(...meshes.map(m=>Math.max(...m.pos.map(p=>p[1]))));
for(const m of meshes)if(m.material===2)for(const p of m.pos)p[1]*=.77/top;

const baseId='piped-sofa-230';
for(const green of [false,true]){
  const {entry,images}=fabric(green);
  const materials=['座墊','靠背','扶手'].map(part=>({name:entry.Name+'・'+part,
    pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
    normalTexture:{index:1}}));
  const id=green?baseId+'-'+entry.Id:baseId;
  const def={id,name:'三人座沙發 230 cm · '+entry.Name,file:'models/'+id+'.glb',dimensions_m:[2.3,.77,.99],
    properties:{type:'sofa',can_sit:true,seat_count:3,seat_height_ratio:42/77,seat_depth_ratio:66/99,
      seat_width_ratio:174/230,seat_back_ratio:-16.5/99},
    accuracy:'visual approximation',reference:'User photographs. Estimated seat height and width.',
    construction:{seats:3,seat_modules:2,seat_depth_mm:660,seat_height_mm:420,front:'+Z',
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
  console.log(def.name,entry.Name,glb.length);
}
