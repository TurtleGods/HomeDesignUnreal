// Runs the kit examples, prints their checks and draws them into Saved/AiLab/examples:  node examples.mjs [name,name]
import fs from 'node:fs';
import sharp from 'sharp';
import {run,check,preview,view} from './modeler.mjs';
const dir=new URL('./examples/',import.meta.url),out=new URL('../../Saved/AiLab/examples/',import.meta.url);
fs.mkdirSync(out,{recursive:true});
const only=process.argv[2],tiles=[];
for(const f of fs.readdirSync(dir).filter(f=>f.endsWith('.js')&&(!only||only.split(',').includes(f.slice(0,-3))))){
  const script=fs.readFileSync(new URL(f,dir),'utf8'),size=script.split('\n')[0].match(/(\d+) x (\d+) x (\d+)/).slice(1).map(Number),t=Date.now();
  try{
    const raw=await run(script),c=check(raw,size);
    console.log(f,Date.now()-t+' ms',c.triangles+' tri',c.actual.map(v=>+v.toFixed(1)).join(' x '),JSON.stringify(c.problems),JSON.stringify(c.notes));
    fs.writeFileSync(new URL(f.slice(0,-3)+'.png',out),await preview(c,raw,460));
    tiles.push(await view(c,raw,{yaw:32,pitch:22,zoom:1,target:[0,0,0],N:420}));
  }catch(e){console.log(f,'FAILED',e.message);}
}
const cols=Math.min(5,tiles.length);
fs.writeFileSync(new URL('all.png',out),await sharp({create:{width:420*cols,height:420*Math.ceil(tiles.length/cols),channels:3,background:'#fff'}}).composite(tiles.map((input,i)=>({input,left:(i%cols)*420,top:Math.floor(i/cols)*420}))).png().toBuffer());
