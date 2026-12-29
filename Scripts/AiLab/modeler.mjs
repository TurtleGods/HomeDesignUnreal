// Turns a modelling script into a checked model on this computer:
// restricted interpreter -> geometry checks -> GLB and preview pictures.
import fs from 'node:fs';
import {getQuickJS} from 'quickjs-emscripten';
import sharp from 'sharp';
import {encodeGlb,png} from '../AssetBuilders/furniture_assets.mjs';
import {makeSurface,SurfaceKinds} from './surfaces.mjs';
import {Library,loadMaterial} from './library.mjs';

const kit='const SurfaceKinds='+JSON.stringify(SurfaceKinds)+',LibraryIds='+JSON.stringify(Library.map(m=>m.id))+';'+fs.readFileSync(new URL('./kit.js',import.meta.url),'utf8');
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]];
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
const unit=v=>{const l=Math.hypot(...v)||1;return [v[0]/l,v[1]/l,v[2]/l];};

// The script sees the kit and plain JavaScript only. Time and memory are bounded.
export async function run(script,{seconds=60,megabytes=512,state='closed'}={}){
  const engine=await getQuickJS(),runtime=engine.newRuntime();
  runtime.setMemoryLimit(megabytes*1024*1024);runtime.setMaxStackSize(1024*1024);
  const until=Date.now()+seconds*1000;
  runtime.setInterruptHandler(()=>Date.now()>until);
  const vm=runtime.newContext();
  const call=(code,file)=>{
    const result=vm.evalCode(code,file);
    if(result.error){
      const e=vm.dump(result.error);result.error.dispose();
      throw new Error(Date.now()>until?`The script ran longer than ${seconds} seconds.`:`${e?.name??'Error'}: ${e?.message??e}\n${String(e?.stack??'').split('\n').slice(0,4).join('\n')}`);
    }
    const value=vm.dump(result.value);result.value.dispose();return value;
  };
  try{
    call(kit,'kit.js');call('globalThis.state='+JSON.stringify(state),'state.js');
    call('"use strict";{\n'+script+'\n}','model.js');
    const raw=JSON.parse(call('__finish()','finish.js'));
    raw.textures=await Promise.all(raw.textures.map(bake));return raw;
  }finally{
    // An interrupted or exhausted interpreter may refuse to tidy up; it is discarded either way.
    try{vm.dispose();runtime.dispose();}catch{}
  }
}

// Unpacks a script's surface into the three pictures a GLB needs.
const encode=v=>Math.round(255*(v<=.0031308?12.92*Math.max(0,v):1.055*Math.min(1,v)**(1/2.4)-.055));
const baked=new Map();
async function bake(t){
  if(!t.preset&&!t.library)return bakeOne(t);
  // A ready-made surface is the same every time a script is run again.
  const key=JSON.stringify(t.preset??t.library);
  if(!baked.has(key)){if(baked.size>24)baked.clear();baked.set(key,t.library?loadMaterial(t.library).then(m=>({...m,levels:shrink(m.rgb,m.n),seam:false})):bakeOne(t));}
  return {...await baked.get(key),name:t.name};
}
function bakeOne({name,size,pixels:n,data,preset}){
  const made=preset&&makeSurface(preset);if(made)({size,n}=made);
  const d=made?null:Buffer.from(data,'latin1'),rgb=Buffer.alloc(n*n*3),normal=Buffer.alloc(n*n*3),orm=Buffer.alloc(n*n*3),height=made?made.height:new Float32Array(n*n);
  if(made)for(let o=0;o<n*n;o++){for(let j=0;j<3;j++)rgb[o*3+j]=encode(made.linear[o*3+j]);orm[o*3]=255;orm[o*3+1]=Math.round(255*made.rough[o]);orm[o*3+2]=255;}
  else for(let o=0;o<n*n;o++){for(let j=0;j<3;j++)rgb[o*3+j]=d[o*6+j];orm[o*3]=255;orm[o*3+1]=d[o*6+3];orm[o*3+2]=255;height[o]=(d.readUInt16BE(o*6+4)-32768)/2000;}
  const step=2*size/n;
  for(let y=0;y<n;y++)for(let x=0;x<n;x++){
    const at=(a,b)=>height[((b+n)%n)*n+(a+n)%n],v=unit([-(at(x+1,y)-at(x-1,y))/step,(at(x,y+1)-at(x,y-1))/step,1]);
    for(let j=0;j<3;j++)normal[(y*n+x)*3+j]=Math.round((v[j]*.5+.5)*255);
  }
  // A tile that does not repeat shows as a line: compare the joins with ordinary neighbours.
  const jump=(p,q)=>[0,1,2].reduce((s,j)=>s+Math.abs(rgb[p*3+j]-rgb[q*3+j]),0);
  let seam=0,usual=0;
  for(let i=0;i<n;i++){seam+=jump(i*n,i*n+n-1)+jump(i,(n-1)*n+i);for(const k of [n>>2,n>>1,(3*n)>>2])usual+=(jump(i*n+k,i*n+k-1)+jump(k*n+i,(k-1)*n+i))/3;}
  return {name,size,n,rgb,normal,orm,levels:shrink(rgb,n),seam:seam/n>usual/n*3+24};
}
// Smaller averaged copies, in linear light, for the preview.
function shrink(rgb,n){
  const levels=[{n,c:Float32Array.from(rgb,v=>(v/255)**2.2)}];
  while(levels.at(-1).n>1){const {n:m,c}=levels.at(-1),h=m/2,q=new Float32Array(h*h*3);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let j=0;j<3;j++)q[(y*h+x)*3+j]=(c[(2*y*m+2*x)*3+j]+c[(2*y*m+2*x+1)*3+j]+c[((2*y+1)*m+2*x)*3+j]+c[((2*y+1)*m+2*x+1)*3+j])/4;levels.push({n:h,c:q});}
  return levels;
}

// size is [width, height, depth] in mm, or null for an object standing open, which may be any size and
// whose doors hang in the air. Problems are worth another attempt; notes are only told to the AI.
export function check(raw,size){
  const problems=[],notes=[],meshes=[];
  if(!raw.meshes.length)return {problems:['The script made no parts.'],notes,meshes,triangles:0};
  for(const t of raw.textures??[])if(t.seam)problems.push(`Texture "${t.name}" does not repeat cleanly at its edges.`);
  let triangles=0;
  for(const m of raw.meshes){
    if(m.pos.some(p=>p.length!==3||!p.every(Number.isFinite))||m.ind.length%3||m.ind.some(i=>!Number.isInteger(i)||i<0||i>=m.pos.length))
      throw new Error('Invalid vertices or indices in '+m.name);
    // Weld, so that seams between patches count as joined.
    const ids=new Map(),pos=[],to=m.pos.map(p=>{
      const key=p.map(x=>Math.round(x*200)).join();
      if(!ids.has(key)){ids.set(key,pos.length);pos.push(p);}
      return ids.get(key);
    });
    // corner: which original point, and so which place on the material, each corner came from.
    let ind=[];const corner=[];
    for(let i=0;i<m.ind.length;i+=3){
      const [a,b,c]=[to[m.ind[i]],to[m.ind[i+1]],to[m.ind[i+2]]];
      if(a!==b&&b!==c&&c!==a&&Math.hypot(...cross(sub(pos[b],pos[a]),sub(pos[c],pos[a])))>1e-7){ind.push(a,b,c);corner.push(m.ind[i],m.ind[i+1],m.ind[i+2]);}
    }
    if(!ind.length){problems.push(`Part "${m.name}" has no surface.`);continue;}
    let volume=0;const edges=new Map();
    for(let i=0;i<ind.length;i+=3){
      const t=[ind[i],ind[i+1],ind[i+2]];
      volume+=dot(pos[t[0]],cross(pos[t[1]],pos[t[2]]));
      for(let j=0;j<3;j++){const k=t[j]+'>'+t[(j+1)%3];edges.set(k,(edges.get(k)??0)+1);}
    }
    let open=0;for(const [k,n] of edges){const [a,b]=k.split('>');if((edges.get(b+'>'+a)??0)!==n)open++;}
    if(volume<0)for(const l of [ind,corner])for(let i=0;i<l.length;i+=3)[l[i+1],l[i+2]]=[l[i+2],l[i+1]];
    if(open)notes.push(`Part "${m.name}" is not a closed solid (${open} loose edges); parts of it may look missing from some sides.`);
    triangles+=ind.length/3;
    meshes.push({name:m.name,material:m.material,along:m.along,pos,ind,corner,rest:m.rest.map(p=>p.map(x=>x/1000))});
  }
  if(!meshes.length)return {problems,notes,meshes,triangles};
  const bounds=list=>{const lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9];for(const m of list)for(const p of m.pos)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],p[k]);hi[k]=Math.max(hi[k],p[k]);}return [lo,hi];};
  const [lo,hi]=bounds(meshes),actual=hi.map((v,k)=>v-lo[k]);
  if(size)['width (X)','height (Y)','depth (Z)'].forEach((label,k)=>{
    if(size[k]!=null&&Math.abs(actual[k]-size[k])>Math.max(2,size[k]*.01))problems.push(`The ${label} is ${actual[k].toFixed(1)} mm; it must be ${size[k]} mm.`);
  });
  if(triangles>200000)problems.push(`${triangles} triangles; stay under 200000.`);
  // Parts whose boxes never come near the rest are probably floating.
  const boxes=meshes.map(m=>bounds([m])),seen=new Set([0]),queue=[0];
  while(queue.length){const a=boxes[queue.pop()];boxes.forEach((b,i)=>{if(!seen.has(i)&&[0,1,2].every(k=>a[0][k]-3<=b[1][k]&&b[0][k]-3<=a[1][k])){seen.add(i);queue.push(i);}});}
  if(seen.size<meshes.length)notes.push('Separate from the rest: '+meshes.filter((_,i)=>!seen.has(i)).slice(0,8).map(m=>`"${m.name}"`).join(', ')+'.');
  // Low parts need something under them that reaches further down, or a level neighbour that has it.
  const held=boxes.map(([a,b],i)=>a[1]-lo[1]<=2||a[1]-lo[1]>=100||boxes.some(([c,d],j)=>j!==i&&c[1]<a[1]-1&&d[1]>a[1]-3&&[0,2].every(k=>Math.min(b[k],d[k])-Math.max(a[k],c[k])>Math.min(2,(b[k]-a[k])/2))));
  for(let again=true;again;){
    again=false;
    boxes.forEach(([a,b],i)=>{if(!held[i]&&boxes.some(([c,d],j)=>held[j]&&Math.abs(c[1]-a[1])<=3&&[0,2].every(k=>a[k]-3<=d[k]&&c[k]-3<=b[k])))again=held[i]=true;});
  }
  if(size)boxes.forEach(([a],i)=>{if(!held[i])problems.push(`Part "${meshes[i].name}" hangs ${(a[1]-lo[1]).toFixed(0)} mm above the floor with nothing under it.`);});
  // Origin at the floor centre, in metres, as every pack model must be.
  const origin=[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2];
  for(const m of meshes)m.pos=m.pos.map(p=>sub(p,origin).map(x=>x/1000));
  return {problems,notes,meshes,triangles,actual,origin};
}

// Normals smooth across shallow angles and split at creases; UVs are metres, projected by facing.
function shade(m,scale=1,crease=Math.cos(40*Math.PI/180)){
  const faces=[],around=m.pos.map(()=>[]);
  for(let i=0;i<m.ind.length;i+=3){
    const t=[m.ind[i],m.ind[i+1],m.ind[i+2]],n=cross(sub(m.pos[t[1]],m.pos[t[0]]),sub(m.pos[t[2]],m.pos[t[0]]));
    t.forEach(v=>around[v].push(faces.length));const r=m.rest?[0,1,2].map(j=>m.rest[m.corner[i+j]]):t.map(v=>m.pos[v]),flat=cross(sub(r[1],r[0]),sub(r[2],r[0]));
    faces.push({t,n,u:unit(n),r,a:(Math.hypot(...flat)>1e-14?flat:n).map(Math.abs)});
  }
  const out={name:m.name,material:m.material,pos:[],norm:[],uv:[],ind:[]},ids=new Map();
  for(const f of faces){
    const a=f.a,axis=a[0]>=a[1]&&a[0]>=a[2]?0:a[1]>=a[2]?1:2;
    for(const [j,v] of f.t.entries()){
      const sum=[0,0,0];for(const k of around[v])if(dot(faces[k].u,f.u)>crease)for(let j=0;j<3;j++)sum[j]+=faces[k].n[j];
      const n=unit(sum),q=f.r[j],[a,b]=axis===0?[2,1]:axis===1?[0,2]:[0,1],turn=m.along===b,uv=[q[turn?b:a]/scale,q[turn?a:b]/scale];
      const key=v+'|'+uv.map(x=>Math.round(x*1e5)).join()+'|'+n.map(x=>Math.round(x*1000)).join();
      if(!ids.has(key)){ids.set(key,out.pos.length);out.pos.push(m.pos[v]);out.norm.push(n);out.uv.push(uv);}
      out.ind.push(ids.get(key));
    }
  }
  return out;
}
const scaleOf=(m,{materials,textures=[]})=>{const t=materials[m.material]?.texture;return t==null?1:textures[t].size/1000;};
export function toGlb(def,checked,raw){
  const {materials,textures=[]}=raw;
  return encodeGlb(def,checked.meshes.map(m=>shade(m,scaleOf(m,raw))),materials.map(m=>{
    const i=m.texture==null?-1:m.texture*3,more={...(m.opacity<1?{alphaMode:'BLEND'}:{}),...(m.glow?{emissiveFactor:m.color,...(m.glow>1?{extensions:{KHR_materials_emissive_strength:{emissiveStrength:m.glow}}}:{})}:{})},pbr={baseColorFactor:[...m.color,m.opacity??1],roughnessFactor:i<0?m.roughness:1,metallicFactor:m.metallic};
    return i<0?{name:m.name,...more,pbrMetallicRoughness:pbr}:{name:m.name,...more,pbrMetallicRoughness:{...pbr,baseColorTexture:{index:i},metallicRoughnessTexture:{index:i+2}},normalTexture:{index:i+1}};
  }),textures.flatMap(t=>t.files??=[t.rgb,t.normal,t.orm].map(b=>png(t.n,t.n,b))),textures.flatMap(t=>[t.name,t.name+' NormalGL',t.name+' ORM']));
}

// Reads a GLB of this project back into plain triangles; a texture counts as its average colour,
// unless textured is set, when it is kept for drawing.
export async function readGlb(bytes,textured=false){
  const jl=bytes.readUInt32LE(12),g=JSON.parse(bytes.subarray(20,20+jl)),bin=bytes.subarray(28+jl);
  const view=i=>{const v=g.bufferViews[i];return bin.subarray(v.byteOffset??0,(v.byteOffset??0)+v.byteLength);};
  const read=i=>{
    const a=g.accessors[i],b=view(a.bufferView),w={SCALAR:1,VEC2:2,VEC3:3}[a.type],s={5121:1,5123:2,5125:4,5126:4}[a.componentType],at=a.byteOffset??0,step=g.bufferViews[a.bufferView].byteStride??w*s,out=[];
    for(let k=0;k<a.count;k++){const row=[];for(let j=0;j<w;j++){const o=at+k*step+j*s;row.push(a.componentType===5126?b.readFloatLE(o):s===4?b.readUInt32LE(o):s===2?b.readUInt16LE(o):b[o]);}out.push(w===1?row[0]:row);}
    return out;
  };
  const materials=[],textures=[];
  for(const m of g.materials??[]){
    const p=m.pbrMetallicRoughness??{};let color=(p.baseColorFactor??[1,1,1]).slice(0,3);
    const more={opacity:m.alphaMode==='BLEND'?p.baseColorFactor?.[3]??1:1,glow:Math.max(0,...(m.emissiveFactor??[0]))};
    if(p.baseColorTexture&&textured){
      const n=512,rgb=await sharp(view(g.images[g.textures[p.baseColorTexture.index].source].bufferView)).removeAlpha().toColourspace('srgb').resize(n,n,{fit:'fill'}).raw().toBuffer();
      textures.push({n,levels:shrink(rgb,n)});more.texture=textures.length-1;
    }else if(p.baseColorTexture){
      const {channels}=await sharp(view(g.images[g.textures[p.baseColorTexture.index].source].bufferView)).stats();
      color=color.map((c,k)=>c*(channels[Math.min(k,channels.length-1)].mean/255)**2.2);
    }
    materials.push({name:m.name,color,...more});
  }
  const meshes=g.meshes.flatMap(m=>m.primitives.map(p=>({name:m.name,material:p.material??0,pos:read(p.attributes.POSITION),norm:read(p.attributes.NORMAL),ind:p.indices===undefined?g.accessors[p.attributes.POSITION].count:read(p.indices),...(textured&&p.attributes.TEXCOORD_0!==undefined?{uv:read(p.attributes.TEXCOORD_0)}:{})})));
  // Triangles that are not indexed are simply in order.
  for(const m of meshes)if(typeof m.ind==='number')m.ind=Array.from({length:m.ind},(_,i)=>i);
  // How much of the object one repeat of each texture covers, which decides how finely it is drawn.
  textures.forEach((t,k)=>{
    let a=0,b=0;
    for(const m of meshes)if(m.uv&&materials[m.material]?.texture===k)for(let i=0;i<m.ind.length;i+=3){
      const [x,y,z]=[0,1,2].map(j=>m.ind[i+j]),[p,q,r]=[x,y,z].map(j=>m.uv[j]);
      a+=Math.hypot(...cross(sub(m.pos[y],m.pos[x]),sub(m.pos[z],m.pos[x])));b+=Math.abs((q[0]-p[0])*(r[1]-p[1])-(q[1]-p[1])*(r[0]-p[0]));
    }
    t.size=1000*Math.sqrt(a/(b||1))||1000;
  });
  return {meshes,materials,textures,normals:true};
}

// Four orthographic views on one sheet: three-quarter front, front, side, three-quarter back.
// Surfaces facing away are not drawn, so inside-out parts show up as holes.
// Under them, one lit close-up, 150 mm wide, of each textured material.
export async function preview(model,raw,N=440){
  const {materials,textures=[]}=raw,list=model.normals?model.meshes:model.meshes.map(m=>shade(m,scaleOf(m,raw))),S=2,W=N*S,tiles=[];
  let radius=0;const lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9];
  for(const m of list)for(const p of m.pos)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],p[k]);hi[k]=Math.max(hi[k],p[k]);}
  const mid=lo.map((v,k)=>(v+hi[k])/2);radius=Math.hypot(...hi.map((v,k)=>v-lo[k]))/2;
  for(const eye of [[.6,.45,1],[0,.03,1],[1,.03,0],[-.6,.45,-1]].map(unit))tiles.push(await draw(list,raw,eye,mid,W*.47/radius,W,N));
  const swatches=materials.filter(m=>m.texture!=null).slice(0,4),L=N>>1,parts=tiles.map((input,i)=>({input,left:(i%2)*N,top:(i>>1)*N}));
  for(const [i,m] of swatches.entries()){
    parts.push({input:await swatch(textures[m.texture],m.color,L),left:i*L,top:N*2});
  }
  return sharp({create:{width:N*2,height:N*2+(swatches.length?L:0),channels:3,background:'#fff'}}).composite(parts).png().toBuffer();
}
// A lit close-up of a texture, wide millimetres across.
async function swatch(t,color,L,wide=150){
  const q=Buffer.alloc(L*L*3),per=wide/t.size/L*t.n,light=unit([-.5,.6,.65]);
  for(let y=0;y<L;y++)for(let x=0;x<L;x++){
    const o=((Math.floor(y*per)%t.n)*t.n+Math.floor(x*per)%t.n)*3,v=[0,1,2].map(j=>t.normal[o+j]/127.5-1),l=.25+.95*Math.max(0,dot(unit(v),light));
    for(let j=0;j<3;j++)q[(y*L+x)*3+j]=Math.round(255*Math.min(1,(color[j]*t.levels[0].c[o+j]*l+.012)**(1/2.2)));
  }
  return sharp(q,{raw:{width:L,height:L,channels:3}}).png().toBuffer();
}
// Library materials side by side, three to a row, each 150 mm wide.
export async function materialSheet(ids,L=256){
  const tiles=await Promise.all(ids.map(async(id,i)=>({input:await swatch(await bake({name:id,library:{id}}),[1,1,1],L),left:i%3*L,top:Math.floor(i/3)*L})));
  return sharp({create:{width:Math.min(3,ids.length)*L,height:Math.ceil(ids.length/3)*L,channels:3,background:'#fff'}}).composite(tiles).png().toBuffer();
}
// One picture from any side. target is in metres; zoom 1 fits the whole object.
export async function view(model,raw,{yaw=30,pitch=20,zoom=1,target,N=768}){
  const list=model.normals?model.meshes:model.meshes.map(m=>shade(m,scaleOf(m,raw))),lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9];
  for(const m of list)for(const p of m.pos)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],p[k]);hi[k]=Math.max(hi[k],p[k]);}
  const y=yaw*Math.PI/180,p=Math.max(-85,Math.min(85,pitch))*Math.PI/180,W=N*2,z=Math.max(.5,Math.min(20,zoom));
  if([y,p,z,...target].some(v=>!Number.isFinite(v)))throw new Error('yaw, pitch, zoom and target must be numbers.');
  const mid=z<=1?lo.map((v,k)=>(v+hi[k])/2):target;
  return draw(list,raw,[Math.sin(y)*Math.cos(p),Math.sin(p),Math.cos(y)*Math.cos(p)],mid,W*.47/(Math.hypot(...hi.map((v,k)=>v-lo[k]))/2)*z,W,N);
}
// flat leaves the light out, so that only the colours of the materials are compared.
function raster(list,raw,eye,mid,k,W,flat=false){
  const {materials,textures=[]}=raw;
    const right=unit([eye[2],0,-eye[0]]),up=cross(eye,right),light=unit([right[0]*-.4+eye[0]*.6,1,right[2]*-.4+eye[2]*.6]);
    const depth=new Float32Array(W*W).fill(-1e9),rgb=Buffer.alloc(W*W*3,240),hit=new Uint8Array(W*W);
    // Glass is drawn last, over what is behind it.
    const clear=m=>materials[m.material]?.opacity??1;
    for(const m of [...list].sort((a,b)=>clear(b)-clear(a))){
      const base=materials[m.material]?.color??[.7,.7,.7],glow=Math.min(1,materials[m.material]?.glow??0),alpha=clear(m),tex=m.uv&&textures[materials[m.material]?.texture];
      const level=tex&&tex.levels[Math.max(0,Math.min(tex.levels.length-1,Math.round(Math.log2(tex.n/(tex.size/1000*k)))))];
      const P=m.pos.map(p=>{const q=sub(p,mid);return [W/2+dot(q,right)*k,W/2-dot(q,up)*k,dot(q,eye)];});
      for(let i=0;i<m.ind.length;i+=3){
        const [ia,ib,ic]=[m.ind[i],m.ind[i+1],m.ind[i+2]],[a,b,c]=[P[ia],P[ib],P[ic]],det=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
        if(det>=-1e-9)continue;
        const x0=Math.max(0,Math.floor(Math.min(a[0],b[0],c[0]))),x1=Math.min(W-1,Math.ceil(Math.max(a[0],b[0],c[0]))),y0=Math.max(0,Math.floor(Math.min(a[1],b[1],c[1]))),y1=Math.min(W-1,Math.ceil(Math.max(a[1],b[1],c[1])));
        for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){
          const v=((x-a[0])*(c[1]-a[1])-(y-a[1])*(c[0]-a[0]))/det,w=((b[0]-a[0])*(y-a[1])-(b[1]-a[1])*(x-a[0]))/det,u=1-v-w;
          if(u<0||v<0||w<0)continue;
          const z=a[2]*u+b[2]*v+c[2]*w,o=y*W+x;if(z<=depth[o])continue;hit[o]=1;if(alpha===1)depth[o]=z;
          const n=[0,1,2].map(j=>m.norm[ia][j]*u+m.norm[ib][j]*v+m.norm[ic][j]*w),l=flat?1:Math.max(glow,.25+.95*Math.max(0,dot(unit(n),light)));
          let t=-1;
          if(level){const f=q=>{const r=m.uv[ia][q]*u+m.uv[ib][q]*v+m.uv[ic][q]*w;return Math.min(level.n-1,Math.floor((r-Math.floor(r))*level.n));};t=(f(1)*level.n+f(0))*3;}
          for(let j=0;j<3;j++){const c=255*Math.min(1,(base[j]*(t<0?1:level.c[t+j])*l+.012)**(1/2.2));rgb[o*3+j]=Math.round(alpha===1?c:rgb[o*3+j]*(1-alpha)+c*alpha);}
        }
      }
    }
    return {rgb,depth,hit};
}
// How alike two models read by readGlb are, seen from five sides. shape is the share of their outlines that coincides,
// 1 when they cover each other exactly; colour is how far their colours are apart where both are, 0 when equal.
export function compare(wanted,made,W=192){
  const lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9];
  for(const m of wanted.meshes)for(const p of m.pos)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],p[k]);hi[k]=Math.max(hi[k],p[k]);}
  const mid=lo.map((v,k)=>(v+hi[k])/2),k=W*.42/(Math.hypot(...hi.map((v,k)=>v-lo[k]))/2),eyes=[[0,0,1],[1,0,0],[0,1,.001],[.6,.45,1],[-.6,.45,-1]].map(unit);
  let shape=0,colour=0;
  for(const eye of eyes){
    const a=raster(wanted.meshes,wanted,eye,mid,k,W,true),b=raster(made.meshes,made,eye,mid,k,W,true);let both=0,either=0,apart=0;
    for(let o=0;o<W*W;o++){
      if(a.hit[o]||b.hit[o])either++;
      if(a.hit[o]&&b.hit[o]){both++;for(let j=0;j<3;j++)apart+=Math.abs(a.rgb[o*3+j]-b.rgb[o*3+j])/765;}
    }
    shape+=both/(either||1)/eyes.length;colour+=(both?apart/both:1)/eyes.length;
  }
  return {shape,colour};
}
async function draw(list,raw,eye,mid,k,W,N){
    const {rgb,depth}=raster(list,raw,eye,mid,k,W);
    // Creases and gaps are darkened, or seams and piping would vanish on plain fabric.
    const shaded=Buffer.from(rgb),near=[];
    for(const r of [2,5,10])for(let i=0;i<8;i++)near.push([Math.round(r*Math.cos(i*Math.PI/4)),Math.round(r*Math.sin(i*Math.PI/4)),r/k]);
    for(let y=10;y<W-10;y++)for(let x=10;x<W-10;x++){
      const o=y*W+x,z=depth[o];if(z<-1e8)continue;
      // Opposite neighbours are averaged, so a slanted flat surface does not darken itself.
      let dark=0;
      for(let i=0;i<near.length;i++){
        if(i%8>3)continue;
        const [dx,dy,r]=near[i],a=depth[o+dy*W+dx],b=depth[o-dy*W-dx];if(a<-1e8||b<-1e8)continue;
        dark+=Math.max(0,Math.min(1,((a+b)/2-z)/r*2));
      }
      const l=1-.6*Math.min(1,dark/5);for(let j=0;j<3;j++)shaded[o*3+j]=Math.round(rgb[o*3+j]*l);
    }
    return sharp(shaded,{raw:{width:W,height:W,channels:3}}).resize(N,N).png().toBuffer();
}
