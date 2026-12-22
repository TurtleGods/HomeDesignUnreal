import {makeCushion} from './upholstery.mjs';
import assert from 'node:assert/strict';
import {encodeGlb} from './furniture_assets.mjs';
import {tile,meshes,welt,fabric,save,hash} from './sofa_weave.mjs';
const {abs,sin,cos,exp,PI}=Math;
const cushion=makeCushion.bind(null,meshes,tile);
const bell=x=>exp(-x*x);


const panel=(name,slot,lo,hi,r)=>cushion(name,slot,1,lo,hi,r.map(x=>[x,x]),p=>p,[24,16,16]);
panel('Front rail',2,[-901,22,-360],[901,292,458],[12,16,16]);
panel('Rear frame',2,[-902,22,-475],[902,655,-337],[15,21,18]);

for(const side of [-1,1]){
  const tag=side<0?'Left ':'Right ';
  for(const z of [-392,392]){
    cushion(tag+(z<0?'rear':'front')+' foot',3,side,[1000,0,z-34],[1076,26,z+34],
      [[6,6],[3,3],[6,6]],p=>p,[8,8,8]);
  }
  const arm=cushion(tag+'arm',2,side,[900,20,-475],[1140,520,475],
    [[14,15],[10,23],[16,17]],([x,y,z],u,v,w)=>[
      x+3*(2*u-1)*sin(PI*v),y+6*v*sin(PI*u),z
    ],[16,20,32]);
  welt(tag+'arm seam',2,arm,.79,.0016);
  const seat=cushion(tag+'seat',0,side,[1,286,-345],[901,450,475],
    [[24,24],[18,32],[28,33]],([x,y,z],u,v,w)=>[
      x+6*(2*u-1)*sin(PI*v),
      y+v*(12*sin(PI*u)+9*sin(PI*w)),
      z+w*(5*sin(PI*v)+1.3*cos(53*u)*bell((v-.2)/.16))
    ],[32,16,32]);
  for(const v of [-.82,.82])welt(tag+'seat seam '+v,0,([a,b,c])=>seat([b,a,c]),v,.0018,[0,1,0]);
  // The front face starts 600 mm behind the seat lip and reclines toward the frame.
  const back=cushion(tag+'back',1,side,[0,423,-387],[900,830,-125],
    [[24,29],[32,32],[32,42]],([x,y,z],u,v,w)=>[
      x+7*(2*u-1)*sin(PI*v),
      y+v*(6*cos(2*PI*u)+2*sin(19*u+side)),
      z-93*v+(2*w-1)*(31*sin(PI*v)+16*sin(PI*u)+
        2.3*cos(47*u+side)*bell((v-.12)/.16))
    ],[40,32,16]);
  welt(tag+'back seam',1,back,-.75,.002);
}
const {entry,images}=fabric(false,{id:'charcoal-weave',name:'炭灰織布',tone:[54,54,59]});
const materials=['座墊','靠墊','框架'].map(part=>({name:entry.Name+'・'+part,
  pbrMetallicRoughness:{baseColorTexture:{index:0},metallicRoughnessTexture:{index:2},roughnessFactor:1,metallicFactor:0},
  normalTexture:{index:1}}));
materials.push({name:'黑色短腳',pbrMetallicRoughness:{baseColorFactor:[.008,.008,.009,1],metallicFactor:0,roughnessFactor:.65}});
const id='charcoal-sofa-228';
const def={id,name:'寬扶手三人座沙發 228 cm · '+entry.Name,file:'models/'+id+'.glb',dimensions_m:[2.28,.83,.95],
  properties:{type:'sofa',can_sit:true,seat_count:3,seat_height_ratio:45/83,seat_depth_ratio:60/95,
    seat_width_ratio:180/228,seat_back_ratio:-12.5/95},
  accuracy:'visual approximation',reference:'User photographs. User dimensions. Arm and frame heights estimated.',
  construction:{seats:3,seat_modules:2,seat_width_mm:1800,seat_depth_mm:600,seat_height_mm:450,arm_width_mm:240,front:'+Z',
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
