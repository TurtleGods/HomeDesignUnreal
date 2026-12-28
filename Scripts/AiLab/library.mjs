// The user's own materials: the packs in SourceAssets/material-packs and those installed in the application.
// The AI picks from them before it makes a surface of its own.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import sharp from 'sharp';

const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..'),N=1024;
const json=f=>JSON.parse(fs.readFileSync(f,'utf8').replace(/^\uFEFF/,''));
const linear=v=>{v/=255;return v<=.04045?v/12.92:((v+.055)/1.055)**2.4;};
const encode=v=>Math.round(255*(v<=.0031308?12.92*Math.max(0,v):1.055*Math.min(1,v)**(1/2.4)-.055));

// Laid floors, tiles and wall finishes are for rooms, not for furniture.
const Rooms=/tile|mosaic|parquet|planks|plaster|cement|concrete|kitkat|whitewash|^rug$|^earth$|^sage$|^marble_01$/i;
const newer=(a,b)=>a.localeCompare(b,'en',{numeric:true})>0;

function found(){
  const list=new Map(),add=(folder,m)=>{
    if(list.has(m.Id)||Rooms.test(m.Id)||!m.Color||!fs.existsSync(path.join(folder,m.Color)))return;
    // Only square surfaces that use their whole picture.
    if((m.DefaultHeight??m.DefaultSize)!==m.DefaultSize||(m.SampleRegion??[0,0,1,1]).join()!=='0,0,1,1')return;
    // Stretched over more than this, a picture is too coarse to stand next to; veined stone is soft anyway.
    if(m.DefaultSize>1.2&&!/marble/i.test(m.Id))return;
    list.set(m.Id,{id:m.Id,name:m.Name,folder,size:m.DefaultSize*1000,mirror:!!m.MirrorRepeat,color:m.Color,normal:m.Normal,rough:m.Roughness,depth:m.NormalDepth??1,scale:m.RoughnessScale??1});
  };
  const folders=d=>fs.existsSync(d)?fs.readdirSync(d,{withFileTypes:true}).filter(e=>e.isDirectory()).map(e=>path.join(d,e.name)):[];
  for(const pack of folders(path.join(root,'SourceAssets/material-packs'))){
    if(fs.existsSync(path.join(pack,'catalog.json')))for(const m of json(path.join(pack,'catalog.json')).Materials)add(pack,m);
    for(const one of folders(pack))if(fs.existsSync(path.join(one,'material.json')))add(one,json(path.join(one,'material.json')));
  }
  // Of several installed versions of a pack, the newest.
  const latest=new Map();
  // The application says where it keeps its packs.
  for(const d of folders(process.env.HOMEFORM_MATERIALS||path.join(root,'Saved/model-packs/.materials'))){
    const [id,version='0']=path.basename(d).split('@');
    if(fs.existsSync(path.join(d,'catalog.json'))&&(!latest.has(id)||newer(version,latest.get(id).version)))latest.set(id,{version,d});
  }
  for(const {d} of latest.values())for(const m of json(path.join(d,'catalog.json')).Materials)add(d,m);
  return [...list.values()];
}

// The average colour the AI chooses by, and whether there is anything to see: a plain colour needs no picture.
async function measured(m){
  const {data,info}=await sharp(path.join(m.folder,m.color)).removeAlpha().toColourspace('srgb').resize(256,256,{fit:'fill'}).raw().toBuffer({resolveWithObject:true}),mean=[0,0,0];
  let light=0,square=0;
  for(let i=0;i<data.length;i+=info.channels){const l=(data[i]+data[i+1]+data[i+2])/765;light+=l;square+=l*l;for(let j=0;j<3;j++)mean[j]+=linear(data[i+j]);}
  const n=data.length/info.channels;
  return {...m,average:mean.map(v=>+(v/n).toFixed(3)),plain:Math.sqrt(Math.max(0,square/n-(light/n)**2))<.012};
}
export const Library=(await Promise.all(found().map(measured))).filter(m=>!m.plain);

export const LibraryGuide=Library.length?`library({id,color:[r,g,b],scale}) returns a texture number for one of the user's own finished materials. They are better than anything surface or texture makes, and match the rest of the user's home. Use one whenever its structure fits: the same kind of weave, pile, wood or stone. Its colour need not match, because color dyes it to the average colour you give while its threads and grain stay; leave color out to keep its own. scale 1 is its true size; keep it between 0.6 and 1.6. Look at the candidates with view_materials when you have that tool. Grain and ribs run along u. Use surface or texture only when no material has the right structure.
${Library.map(m=>`  '${m.id}' ${m.name}, colour [${m.average.join(', ')}]`).join('\n')}
`:'';

const read=async(file,n=N)=>(await sharp(file).removeAlpha().toColourspace('srgb').resize(n,n,{fit:'fill'}).raw().toBuffer({resolveWithObject:true}));
// The three pictures of a material, in this kit's form: colour, a normal map with green up, and roughness.
export async function loadMaterial({id,color,scale=1}){
  const m=Library.find(k=>k.id===id);if(!m)throw new Error('There is no material '+id);
  const file=f=>f&&fs.existsSync(path.join(m.folder,f))?path.join(m.folder,f):null,n=m.mirror?N/2:N;
  const open=async f=>{if(!file(f))return null;const {data,info}=await read(file(f),n);return (x,y,j)=>data[(y*n+x)*info.channels+Math.min(j,info.channels-1)];};
  const [c,b,r]=await Promise.all([open(m.color),open(m.normal),open(m.rough)]);
  // Grain must run along u: turn a picture whose lines run the other way.
  let across=0,down=0;
  for(let y=0;y<n-1;y+=2)for(let x=0;x<n-1;x+=2){across+=Math.abs(c(x+1,y,1)-c(x,y,1));down+=Math.abs(c(x,y+1,1)-c(x,y,1));}
  const turn=across>down*1.25;
  const rgb=Buffer.alloc(N*N*3),normal=Buffer.alloc(N*N*3),orm=Buffer.alloc(N*N*3);
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    // A material that repeats by mirroring becomes one tile of four reflections.
    const fx=m.mirror&&x>=n,fy=m.mirror&&y>=n,p=fx?N-1-x:x,q=fy?N-1-y:y,[u,v]=turn?[q,n-1-p]:[p,q],o=(y*N+x)*3;
    for(let j=0;j<3;j++)rgb[o+j]=c(u,v,j);
    let a=b?(b(u,v,0)/127.5-1)*m.depth:0,d=b?(b(u,v,1)/127.5-1)*m.depth:0;const up=b?Math.max(.05,b(u,v,2)/127.5-1):1;
    if(turn)[a,d]=[d,-a];
    if(fx)a=-a;if(fy)d=-d;
    const l=Math.hypot(a,d,up);[a,d,up/l].forEach((k,j)=>{normal[o+j]=Math.round(((j<2?k/l:k)*.5+.5)*255);});
    orm[o]=255;orm[o+1]=r?Math.min(255,Math.round(r(u,v,0)*m.scale)):180;orm[o+2]=255;
  }
  if(color){
    // Dyed: every pixel keeps its lightness relative to the average.
    const table=Array.from({length:256},(_,i)=>linear(i)),mean=[0,0,0];
    for(let i=0;i<rgb.length;i++)mean[i%3]+=table[rgb[i]]/(N*N);
    const grey=(mean[0]+mean[1]+mean[2])/3;
    for(let i=0;i<rgb.length;i+=3){
      const own=[0,1,2].map(j=>table[rgb[i+j]]/Math.max(mean[j],grey*.05,1e-4));
      for(let j=0;j<3;j++)rgb[i+j]=encode(color[j]*own[j]);
    }
  }
  return {size:m.size*(m.mirror?2:1)*scale,n:N,rgb,normal,orm};
}
