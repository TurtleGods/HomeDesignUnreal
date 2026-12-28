// What an object must be able to do in the application, chosen by the user before it is built.
// Each function has words for the user, a task for the AI, a check against the geometry, and the
// catalogue properties the application reads. Nothing here is taken on trust: a seat the AI
// declares where there is no seat is a problem, as a wrong size is.
import {run,check} from './modeler.mjs';

export const Functions={
  sit:{label:'可以坐',task:`People sit on it. Call seatAt({kind:'chair'|'sofa'|'bed',height,back,front,width,tilt}): height of the seat's surface at its middle, z of the seat's rear edge where the back begins, z of its front edge, usable width between the arms, and the backward tilt of the seat in degrees (0 when level). For a bed give the last 450 mm at its foot end.`},
  open:{label:'可以打開',task:`It opens. The script is run once with state==='closed' and once with state==='open'; move the doors, drawers, lid or cloth according to state and leave everything else exactly where it is. Doors swing towards +Z about their hinge edge: with the hinge on the -X side rotate([0,-100,0],hinge), on the +X side rotate([0,100,0],hinge). Turn a door's handle and glass with it. The body must really be hollow, with walls, back, shelves or drawers inside, because the inside is seen; guess a plain inside if no photo shows it.`},
  left:{label:'可以往左開',task:`It slides or draws open to the left, which is -X as seen from the front. The script is also run with state==='left'; in that state move the sash, screen, door or cloth towards -X and leave everything else, such as frame, track and rail, exactly where it is. It must stay on its track. Cloth gathers into narrower, deeper pleats instead of shrinking.`},
  right:{label:'可以往右開',task:`It slides or draws open to the right, which is +X as seen from the front. The script is also run with state==='right'; in that state move the sash, screen, door or cloth towards +X and leave everything else, such as frame, track and rail, exactly where it is. It must stay on its track. Cloth gathers into narrower, deeper pleats instead of shrinking.`},
  support:{label:'可以放東西',task:`Things are put on it. Call supportAt({kind:'table'|'cabinet'|'tvstand'|'storage'|'shelf',heights:[...]}) with the height of every level surface that things can stand on: the top, and each open shelf. Those surfaces must be real, flat and level.`},
  rest:{label:'可以放在桌面上',task:`It is a small thing that stands on tables and cabinets, so its underside must be flat enough to stand on. There is nothing to call.`},
  rail:{label:'可以掛衣服',task:`Clothes hangers hang on its rail. Call railAt({length,top,z}): the free straight length of the rail, the height of the top of the bar, and the z of its middle. The rail runs along X, centred on X=0, with at least 400 mm free below it.`},
  hook:{label:'可以被掛起來',task:`It hangs from a rail by its hook. Call hookAt([x,y,z]) with the point inside the hook that rests on the rail: the underside of the top of its curve. The hook's opening must take a bar 25 mm thick that runs along X, square to the hanger's plane or turned with it as in the photos.`},
  light:{label:'可以發光',task:`It gives light. Call lightAt({kind:'omni'|'spot',at:[x,y,z],angle,lumens,kelvin,shade}): 'omni' for a shade that glows all round, 'spot' for one that shines downwards, with angle the half width of its cone in degrees; at is the bulb, not inside solid material. For a lamp that hangs from the ceiling also give shade:[diameter,height] of the shade without its cord. Give the bulb or the shade a material with glow.`}
};
const Opens={open:['打開','關上'],left:['往左打開','關上'],right:['往右打開','關上']};
export const None='無';
export const states=need=>Object.keys(Opens).filter(s=>need.includes(s));

// One function a line, in the user's words or by its short name. An unanswered list is null: that is not the same as none.
export function parse(text){
  const lines=text.replace(/^\uFEFF/,'').split(/\r?\n/).map(l=>l.replace(/[#＃].*/,'').trim()).filter(Boolean);
  if(!lines.length)return null;
  const need=[];
  for(const l of lines){
    if(l===None||l==='none'){if(lines.length>1)throw new Error(`「${None}」不能和其他功能一起選。`);return [];}
    const id=Object.keys(Functions).find(k=>k===l||Functions[k].label===l);
    if(!id)throw new Error(`不認得的功能「${l}」。可以選：${Object.values(Functions).map(f=>f.label).join('、')}、${None}`);
    if(!need.includes(id))need.push(id);
  }
  return valid(need);
}
export function valid(need){
  for(const id of need)if(!Object.hasOwn(Functions,id))throw new Error('Unknown function '+id);
  if(need.includes('rail')&&need.includes('hook'))throw new Error('「可以掛衣服」和「可以被掛起來」只能選一個。');
  if(need.includes('open')&&(need.includes('left')||need.includes('right')))throw new Error('「可以打開」不能和往左、往右一起選。');
  return need;
}
// Only a hint for the person choosing, from the object's name.
const Usual=[[/沙發|椅|凳|床/,['sit']],[/冰箱|衣櫃|烤箱|微波爐/,['open']],[/簾|紗窗|拉門/,['left','right']],[/桌|茶几|層架|書架/,['support']],[/櫃/,['open','support']],[/衣桿|吊衣|掛衣/,['rail']],[/^(?!.*(桿|架子)).*衣架/,['hook']],[/燈/,['light']],[/花瓶|水壺|咖啡機/,['rest']]];
export const suggest=name=>Usual.find(([r])=>r.test(name))?.[1]??[];
export const template=name=>`# 這個物件需要哪些功能？把需要的那幾行前面的 # 刪掉。都不需要就只刪掉「${None}」前面的 #。
${suggest(name).length?'# 依名稱推測可能需要：'+suggest(name).map(f=>Functions[f].label).join('、')+'\n':''}${[...Object.values(Functions).map(f=>f.label),None].map(l=>'# '+l).join('\n')}
`;

// The part of the request that tells the AI what the object must do.
export const brief=need=>need.length?`\nIt must work in the application, not only look right. Required functions, each of which is checked:\n${need.map(f=>`- ${f}: ${Functions[f].task}`).join('\n')}`
  :'\nIt needs no function: build it closed and still.';

// Where the vertical line through x, z crosses the model, from the top down. Metres.
function crossings(meshes,x,z){
  const out=[];
  for(const m of meshes)for(let i=0;i<m.ind.length;i+=3){
    const [a,b,c]=[m.pos[m.ind[i]],m.pos[m.ind[i+1]],m.pos[m.ind[i+2]]],d=(b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2]);
    if(Math.abs(d)<1e-12)continue;
    const v=((z-a[2])*(c[0]-a[0])-(x-a[0])*(c[2]-a[2]))/d,w=((b[2]-a[2])*(x-a[0])-(b[0]-a[0])*(z-a[2]))/d;
    if(v>=0&&w>=0&&v+w<=1)out.push({y:a[1]+v*(b[1]-a[1])+w*(c[1]-a[1]),up:d>0});
  }
  return out.sort((p,q)=>q.y-p.y);
}
const area=(a,b,c)=>{const u=b.map((x,k)=>x-a[k]),v=c.map((x,k)=>x-a[k]);return [u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]].map(x=>x/2);};
function levelArea(meshes,y){
  let sum=0;
  for(const m of meshes)for(let i=0;i<m.ind.length;i+=3){
    const t=[0,1,2].map(k=>m.pos[m.ind[i+k]]);if(t.some(p=>Math.abs(p[1]-y)>.003))continue;
    const n=area(...t),size=Math.hypot(...n);if(n[1]>.98*size)sum+=size;
  }
  return sum;
}
function middleX(meshes,origin){
  let sum=0,all=0;
  for(const m of meshes)for(let i=0;i<m.ind.length;i+=3){const t=[0,1,2].map(k=>m.pos[m.ind[i+k]]),s=Math.hypot(...area(...t));sum+=s*(t[0][0]+t[1][0]+t[2][0])/3;all+=s;}
  return sum/all+origin[0]/1000;
}
const mm=v=>(v*1000).toFixed(0)+' mm',round=v=>Math.round(v*1e4)/1e4;

// Compares what the script declared with what it built. Returns problems for the AI and properties for the application.
function judge(need,raw,checked,others){
  const problems=[],properties={type:'object',can_sit:false},{meshes,origin,actual}=checked,[W,H,D]=actual.map(v=>v/1000),uses=raw.uses??{};
  const X=v=>(v-origin[0])/1000,Y=v=>(v-origin[1])/1000,Z=v=>(v-origin[2])/1000,missing=(f,call)=>problems.push(`Function "${f}" is required: call ${call}.`);
  const within=(x,y,z)=>Math.abs(x)<=W/2+.002&&y>=-.002&&y<=H+.002&&Math.abs(z)<=D/2+.002;
  if(need.includes('light')){
    const l=uses.light;
    if(!l)missing('light','lightAt');
    else{
      const at=[X(l.at[0]),Y(l.at[1]),Z(l.at[2])];
      if(!within(...at))problems.push('light: the point given to lightAt lies outside the object.');
      if(!raw.materials.some((m,i)=>m.glow>0&&meshes.some(p=>p.material===i)))problems.push('light: no part has a material with glow, so the lamp would look dark.');
      properties.type='lamp';
      properties.light={enabled:true,kind:l.kind,lumens:l.lumens,range_m:5,color_temperature_kelvin:l.kelvin,...(l.kind==='spot'?{spot_angle_degrees:l.angle}:{}),position_ratio:[at[0]/W,at[1]/H,at[2]/D].map(round)};
      if(l.shade)properties.hanging={shade_height_m:round(l.shade[1]/1000),shade_diameter_m:round(l.shade[0]/1000)};
    }
  }
  if(need.includes('sit')){
    const s=uses.seat;
    if(!s)missing('sit','seatAt');
    else{
      const y=Y(s.height),back=Z(s.back),front=Z(s.front),w=s.width/1000;
      if(front-back<.2||w<.25||front>D/2+.005||back<-D/2-.005||w>W+.005)problems.push(`sit: the seat given to seatAt is ${mm(front-back)} deep and ${mm(w)} wide, which is too small for a person or reaches outside the object. front must lie towards +Z.`);
      else{
        // Asked at three places, as one of them may fall on the joint between two cushions.
        const seen=[-.25,0,.25].map(k=>{const list=crossings(meshes,k*w,(back+front)/2).filter(c=>c.up&&c.y<y+.6);return list[0]?.y;}),right=seen.filter(v=>v!==undefined&&Math.abs(v-y)<=.03);
        if(right.length<2)problems.push(`sit: seatAt says the seat is ${mm(y)} high, but at its middle the model's surface is at ${seen.map(v=>v===undefined?'nothing':mm(v)).join(', ')}. The seat must be there with 600 mm free above it.`);
        if(y<.2||y>.9)problems.push(`sit: a seat ${mm(y)} high cannot be sat on.`);
      }
      properties.type=s.kind;properties.can_sit=true;
      Object.assign(properties,{seat_height_ratio:round(y/H),seat_back_ratio:round(back/D),seat_depth_ratio:round((front-back)/D),seat_width_ratio:round(Math.min(1,w/W))});
      if(s.tilt)Object.assign(properties,{seat_tilt_degrees:s.tilt,seat_reference_height_depth_ratio:round(H/D)});
    }
  }
  if(need.includes('support')){
    const s=uses.support;
    if(!s)missing('support','supportAt');
    else{
      for(const h of s.heights)if(levelArea(meshes,Y(h))<.01)problems.push(`support: there is no level surface of at least 100 x 100 mm at the height ${h} mm given to supportAt.`);
      // The application puts things only on these types; being sat on does not depend on the type.
      properties.type=s.kind;properties.support_surface_height_m=round(Y(Math.max(...s.heights)));
    }
  }
  if(need.includes('rest'))properties.rests_on_surfaces=true;
  if(need.includes('rail')){
    const r=uses.rail;
    if(!r)missing('rail','railAt');
    else{
      const y=Y(r.top),z=Z(r.z),l=r.length/1000,bad=[],low=[];
      if(l<.1||l>W+.002)problems.push('rail: the length given to railAt does not fit the object.');
      else for(const k of [-.45,-.2,0,.2,.45]){
        const list=crossings(meshes,k*l,z).filter(c=>c.up);
        if(!list.some(c=>Math.abs(c.y-y)<=.004))bad.push(mm(k*l));
        if(list.some(c=>c.y<y-.08&&c.y>y-.4))low.push(mm(k*l));
      }
      if(bad.length)problems.push(`rail: there is no bar with its top at ${mm(y)} at x = ${bad.join(', ')}. It must be straight, level and centred on X=0.`);
      if(low.length)problems.push(`rail: something is less than 400 mm below the rail at x = ${low.join(', ')}, where clothes hang.`);
      Object.assign(properties,{can_hang_clothes:true,rail_length_ratio:round(l/W),rail_height_ratio:round(y/H),rail_depth_ratio:round(z/D+.5),rail_angle_degrees:0});
    }
  }
  if(need.includes('hook')){
    const h=uses.hook;
    if(!h)missing('hook','hookAt');
    else{
      const p=[X(h[0]),Y(h[1]),Z(h[2])];
      if(!crossings(meshes,p[0],p[2]).some(c=>!c.up&&Math.abs(c.y-p[1])<=.004))problems.push('hook: the point given to hookAt is not on the underside of the hook, where the rail would carry it.');
      Object.assign(properties,{can_be_hung:true,hook_x_ratio:round(p[0]/W),hook_y_ratio:round(p[1]/H),hook_z_ratio:round(p[2]/D)});
    }
  }
  const closed=middleX(meshes,origin);
  for(const o of others){
    const flat=c=>c.meshes.flatMap(m=>m.pos.map(p=>p.map((v,k)=>v+c.origin[k]/1000))),a=flat(checked),b=flat(o.checked);
    if(a.length===b.length&&!a.some((p,i)=>Math.hypot(p[0]-b[i][0],p[1]-b[i][1],p[2]-b[i][2])>.02)){problems.push(`${o.state}: the model is the same as when closed. Use the global variable state to move what opens.`);continue;}
    if(o.checked.origin[1]<origin[1]-1)problems.push(`${o.state}: something moves below the floor.`);
    const shift=middleX(o.checked.meshes,o.checked.origin)-closed;
    if(o.state==='left'&&shift>-.0005||o.state==='right'&&shift<.0005)problems.push(`${o.state}: what opens does not move to the ${o.state} (${o.state==='left'?'-X':'+X'}).`);
  }
  return {problems,properties};
}

// Runs a script in every state it needs and checks all of it. The first result is the closed object.
export async function construct(script,size,need=[]){
  valid(need);
  const raw=await run(script),checked=check(raw,size),others=[];
  const all={raw,checked,problems:[...checked.problems],notes:checked.notes,others,properties:{type:'object',can_sit:false}};
  if(!checked.meshes.length)return all;
  for(const state of states(need)){
    let r;try{r=await run(script,{state});}catch(e){throw new Error(`With state==='${state}': ${e.message}`);}
    // An open object may be any size, and an open door hangs in the air.
    const c=check(r,null);
    if(!c.meshes.length){all.problems.push(`${state}: the script made no parts.`);continue;}
    all.notes=[...new Set([...all.notes,...c.notes.map(n=>`${state}: ${n}`)])];
    others.push({state,raw:r,checked:c});
  }
  const result=judge(need,raw,checked,others);
  all.problems.push(...result.problems);all.properties=result.properties;
  return all;
}

// Catalogue entries for a built object: itself, and a hidden one for each way it opens.
export function entries(id,name,built){
  const at=built.checked.origin,entry=(id,name,part,properties)=>({part,def:{id,name,file:`models/${id}.glb`,dimensions_m:part.checked.actual.map(v=>Math.round(v*10)/1e4),properties}});
  return [entry(id,name,built,built.properties),...built.others.map(o=>entry(`${id}-${o.state}`,`${name}（${Opens[o.state][0]}）`,o,{type:'object',can_sit:false,variant_of:id,
    variant_offset_m:o.checked.origin.map((v,k)=>round((v-at[k])/1000)),open_label:Opens[o.state][0],close_label:Opens[o.state][1],open_direction:o.state}))];
}

// The functions a pack model already has, so that the test set asks for the same ones.
export const needOf=(p={},opens=false)=>valid([
  ...(p.can_sit?['sit']:[]),...(opens?['open']:[]),...(['table','cabinet','tvstand','storage','shelf'].includes(p.type)?['support']:[]),
  ...(p.rests_on_surfaces?['rest']:[]),...(p.can_hang_clothes?['rail']:p.can_be_hung?['hook']:[]),...(p.light?['light']:[])]);
