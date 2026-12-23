import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb} from './furniture_assets.mjs';
import {roundedBox} from './rounded_box.mjs';
import {turn} from './pendant_lathe.mjs';

const root=new URL('../../SourceAssets/model-packs/appliances/',import.meta.url);
const id='xiaomi-vacuum-6-pro',meshes=[];
const def={id,name:'Xiaomi 掃拖機器人 6 Pro（含基座）',file:'models/'+id+'.glb',
  dimensions_m:[.36,.582,.47],properties:{type:'object',can_sit:false},
  accuracy:'visual approximation',reference:'User product views and measurements. Bay, trim and sensor details estimated.',
  construction:{dock_mm:[360,289,582],overall_depth_mm:470,robot_diameter_mm:350,
    robot_height_mm:90,front:'+Z',docked:true,scanner_retracted:true}};
const materials=[
  ['基座白色外殼',[.89,.906,.92],.34,0],
  ['機器人白色外殼',[.92,.93,.94],.29,0],
  ['坡道與托盤',[.56,.58,.61],.45,.08],
  ['霧銀飾條',[.66,.68,.69],.27,.83],
  ['霧黑橡膠與邊刷',[.012,.013,.016],.64,0],
  ['感測器黑玻璃',[.008,.012,.019],.12,.25],
  ['石墨灰接縫',[.175,.19,.205],.4,.22],
  ['鏡頭紅環',[.68,.024,.008],.32,.18],
  ['光源視窗',[1,.96,.82],.2,0],
  ['光學鏡片',[.015,.042,.063],.08,.52]
].map(([name,rgb,roughnessFactor,metallicFactor])=>({name,pbrMetallicRoughness:{
  baseColorFactor:[...rgb,1],roughnessFactor,metallicFactor}}));
const {sin,cos,PI,hypot}=Math,mm=v=>v.map(x=>x/1000);
const unit=v=>v.map(c=>c/hypot(...v));
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];
function box(name,mat,size,center,r=.5){
  roundedBox(meshes,name,mm(size),mm(center),mat,r/1000,4);
  return meshes.at(-1);
}
function place(m,center,rotate=v=>v){
  m.pos=m.pos.map(p=>rotate(p).map((x,i)=>x+center[i]/1000));
  m.norm=m.norm.map(rotate);
  return m;
}
function disc(name,mat,center,profile,n=32,rotate){
  turn(meshes,name,mat,profile,n);
  return place(meshes.at(-1),center,rotate);
}
const front=([x,y,z])=>[x,-z,y];
const yaw=a=>([x,y,z])=>[x*cos(a)+z*sin(a),y,z*cos(a)-x*sin(a)];

// Extruded rounded rectangle with a much smaller rolled edge on each face.
function shell(name,material,w,d,h,r,bevel,center,rotate){
  const m={name,material,pos:[],norm:[],uv:[],ind:[]};
  const n=12,count=4*(n+1);
  let prev=-1;
  for(const top of [false,true])for(let j=0;j<=4;j++){
    const tilt=(top?j:j-4)*PI/8,shrink=bevel*(1-cos(tilt));
    const y=(top?1:-1)*(h/2-bevel)+bevel*sin(tilt),first=m.pos.length;
    for(let k=0;k<count;k++){
      const q=Math.floor(k/(n+1)),t=(q+k%(n+1)/n)*PI/2;
      const x=(q===0||q===3?1:-1)*(w/2-r)+(r-shrink)*cos(t);
      const z=(q<2?1:-1)*(d/2-r)+(r-shrink)*sin(t);
      m.pos.push(mm([x,y,z]));m.norm.push([cos(t)*cos(tilt),sin(tilt),sin(t)*cos(tilt)]);
      m.uv.push([x/300,z/300+y/300]);
      const next=(k+1)%count;
      if(prev>=0)m.ind.push(prev+k,first+k,prev+next,prev+next,first+k,first+next);
      if((!top&&j===0)||(top&&j===4)){
        const c=first+count;
        m.ind.push(c,...(top?[first+next,first+k]:[first+k,first+next]));
      }
    }
    if((!top&&j===0)||(top&&j===4)){
      m.pos.push(mm([0,y,0]));m.norm.push([0,top?1:-1,0]);m.uv.push([0,0]);
    }
    prev=first;
  }
  meshes.push(m);
  return place(m,center,rotate);
}
// The cabinet ends at Z=54. Keep the lower bay open to the front.
shell('Station upper tank',0,360,289,282,27,2.2,[0,439,-90.5]);
shell('Tank lid seam',6,357,286,1,26,.22,[0,580.3,-90.5]);
shell('Water tank lid',0,359,288,1.3,26,.45,[0,581.35,-90.5]);
shell('Access panel joint',2,358,287,2,26,.35,[0,297,-90.5]);
shell('Service panel',0,360,289,143,27,1.6,[0,224.5,-90.5]);
shell('Brushed lower lip',3,358,287,13,26,.8,[0,146.5,-90.5]);
shell('Undertray shadow',6,348,276,4,22,.8,[0,139,-90.5]);
box('Dock spine',0,[360,143,60],[0,71.5,-205],4);
box('Charging recess',6,[330,105,5],[0,73,-174],2);
for(const side of [-1,1]){
  box('Side jamb',0,[4,142,237],[side*178,71,-88],1.2);
  box('Bay lining',2,[2,116,207],[side*176,79,-73],.5);
}
disc('Status light',8,[0,146,53],[[0,0],[2,0],[2,.7],[0,.7]],20,front);

// Fold the deck down to a 2 mm leading edge. Front corners are clipped.
const tray={name:'Sloping wash tray',material:2,pos:[],norm:[],uv:[],ind:[]};
function quad(a,b,c,d){
  const n=unit(cross(sub(b,a),sub(c,a))),k=tray.pos.length;
  for(const p of [a,b,c,d]){
    tray.pos.push(mm(p));tray.norm.push(n);tray.uv.push([p[0]/300,(p[1]+p[2])/300]);
  }
  tray.ind.push(k,k+1,k+2,k,k+2,k+3);
}
const rows=[[-180,20,179.8],[98,20,179.8],[218,4.23,179.8],[230,2.66,175],[235,2,164]]
  .map(([z,h,w])=>[[-w,0,z],[-w,h,z],[w,h,z],[w,0,z]]);
for(let i=1;i<rows.length;i++)for(let j=0;j<4;j++){
  const a=rows[i-1],b=rows[i],k=(j+1)%4;
  quad(a[j],b[j],b[k],a[k]);
}
quad(...rows[0]);quad(...rows.at(-1).slice().reverse());meshes.push(tray);
const slope=-18/137;
for(const side of [-1,1])for(let i=0;i<4;i++){
  const rib=box('Ramp traction rib',2,[2,.95,122],[side*(96+6*i),12.1,160],.22);
  rib.pos.forEach(p=>p[1]+=slope*(p[2]-.16));
}

// Independent robot geometry, parked on the deck, Y=20..110 mm.
const firstRobot=meshes.length,body=[0,20,6];
disc('Undercarriage',4,body,[[0,6],[148,6],[158,10],[167,14],[167,21],[0,21]],96);
disc('Bumper',1,body,[[0,15],[172,15],[174.6,16.4],[175,18],[175,83],[174,85],[171,86],[0,86]],144);
disc('Lid gasket',2,body,[[0,85],[168,85],[168,87],[0,87]],128);
disc('Top cover',1,body,[[0,86],[163,86],[164,87],[163,88],[160,88.5],[0,88.5]],128);
shell('Control panel',6,57,101,2,28,.5,[0,108.7,75]);
disc('Retracted scanner',4,[0,109,51],[[0,0],[24,0],[24,.6],[0,.6]],64);
disc('Scanner cap',3,[0,109,51],[[0,0],[21,0],[21,.8],[20,1],[0,1]],64);
for(const z of [93,112])disc('Button',0,[0,109.7,z],[[2.6,0],[3.4,0],[3.4,.23],[2.6,.23],[2.6,0]],20);
shell('Top infrared port',5,10,5,1,2,.25,[0,108.6,150]);
for(const side of [-1,1]){
  disc('Drive wheel',4,[side*98,42,-40],[[0,-12],[20,-12],[22,-10],[22,10],[20,12],[0,12]],36,([x,y,z])=>[y,-x,z]);
  disc('Mop pad',6,[side*72,20,-74],[[0,0],[64,0],[68,2],[68,9],[0,9]],56);
  const cx=side*99,cz=107;
  disc('Brush hub',4,[cx,25,cz],[[0,0],[15,0],[15,8],[0,8]]);
  for(const a of [-.48,.63,2.75]){
    for(let strand=-2;strand<=2;strand++){
      const angle=side*(a+strand*.026);
      const m=box('Edge brush',4,[2,1.6,85],[0,0,0],.4);
      place(m,[cx+sin(angle)*47,24,cz+cos(angle)*47],yaw(angle));
      m.pos.forEach(p=>p[1]+=-Math.max(0,p[2]-.107)*.034);
    }
  }
  for(let i=0;i<7;i++){
    const angle=side*(1.20+i*.036);
    place(box('Air vent',6,[2,15+10*sin(PI*i/6),1],[0,0,0],.3),
      [175*sin(angle),70,6+175*cos(angle)],yaw(angle));
  }
}
disc('Front caster',4,[0,31,142],[[0,-8],[11,-8],[11,8],[0,8]],28,([x,y,z])=>[y,-x,z]);

// Wrap the dark surround around the cylindrical bumper.
const sensor={name:'Curved optical surround',material:4,pos:[],norm:[],uv:[],ind:[]};
for(let i=0;i<=64;i++){
  const x=78.5*sin((i/64-.5)*PI),a=x/175;
  const half=18.5+Math.sqrt(Math.max(0,64-Math.max(0,Math.abs(x)-70.5)**2));
  const k=i*4;
  for(const [r,y] of [[174,-half],[177,-half],[177,half],[174,half]]){
    sensor.pos.push(mm([r*sin(a),69+y,6+r*cos(a)]));
    sensor.norm.push(yaw(a)([0,0,r===177?1:-1]));
    sensor.uv.push([x/157+.5,y/53+.5]);
  }
  if(i<64)for(let j=0;j<4;j++){
    const l=k+j,h=k+(j+1)%4;
    sensor.ind.push(l,l+4,h,h,l+4,h+4);
  }
  if(i===0)sensor.ind.push(0,1,2,0,2,3);
  if(i===64)sensor.ind.push(k,k+2,k+1,k,k+3,k+2);
}
meshes.push(sensor);
shell('Camera bezel',6,71,46,6,10,1,[0,69,182],front);
shell('Black optical window',5,65,40,4,8,1,[0,69,186],front);
for(const side of [-1,1]){
  const a=side*.306;
  for(const [w,h,r,mat] of [[14,37,177.8,5],[5,27,179,8]])
    shell('Lamp window',mat,w,h,2,2,.4,[r*sin(a),69,6+r*cos(a)],p=>yaw(a)(front(p)));
}
for(const x of [-20,-6,7,20]){
  const r=x===-20?5.5:4;
  disc('Lens rim',x===-20?7:6,[x,78,188],[[0,0],[r,0],[r,1],[0,1]],24,front);
  disc('Lens',9,[x,78,189],[[0,0],[r-1,0],[r-1,.45],[0,.7]],24,front);
}

// Batch like materials separately for the station and vacuum.
const batches=new Map();
for(const [i,m] of meshes.entries()){
  const key=(i<firstRobot?'Dock':'Robot')+' '+m.material;
  if(!batches.has(key))batches.set(key,{name:key,material:m.material,pos:[],norm:[],uv:[],ind:[]});
  const batch=batches.get(key),base=batch.pos.length;
  batch.ind.push(...m.ind.map(k=>k+base));
  for(const field of ['pos','norm','uv'])batch[field].push(...m[field]);
}
const glb=encodeGlb(def,[...batches.values()],materials,[]);
const doc=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
for(const [prefix,size] of [['',[360,582,470]],['Robot',[350,90,null]]]){
  const bounds=doc.meshes.filter(m=>m.name.startsWith(prefix)).map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
  size.forEach((target,k)=>{
    const min=Math.min(...bounds.map(b=>b.min[k])),max=Math.max(...bounds.map(b=>b.max[k]));
    if(target!==null)assert(Math.abs((max-min)*1000-target)<1e-5,[prefix,k,min,max]);
  });
}
def.sha256=createHash('sha256').update(glb).digest('hex');
for(const [file,data] of [[def.file,glb],['source/'+id+'.json',Buffer.from(JSON.stringify(def,null,2)+'\n')]]){
  const dest=new URL(file,root);
  if(process.argv.includes('--check'))assert(fs.readFileSync(dest).equals(data));
  else fs.writeFileSync(dest,data);
}
console.log(def.name,glb.length);
