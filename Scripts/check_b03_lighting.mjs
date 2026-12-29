// Run after -HomeformUplightSmoke with the B03 bedroom fixture at 1280x720.
import {createRequire} from 'node:module';
import {readFileSync,statSync} from 'node:fs';
const sharp=createRequire(new URL('./AiLab/package.json',import.meta.url))('sharp');
const saved=new URL('../Saved/',import.meta.url);
const log=new URL('Logs/HomeformB09.log',saved);
if(!readFileSync(log,'utf8').includes('HOMEFORM_UPLIGHT_COMPLETE failures=0'))
  throw Error('Run the B03 lighting smoke test first. Check the Unreal log.');

// Fixed camera. Exclude the luminous strip itself. The lower patch lies below
// the upward lights' emitting plane, beyond their direct illumination.
const patches={ceiling:[540,18,180,36],wall:[540,320,180,70]};
async function measure(mode,state){
    const file=new URL('Screenshots/b03-'+mode+'-'+state+'.png',saved);
    if(statSync(file).mtimeMs < statSync(log).mtimeMs-180000)throw Error('Stale screenshot: '+file);
    const {data,info}=await sharp(readFileSync(file)).removeAlpha().raw().toBuffer({resolveWithObject:true});
    if(info.width!==1280||info.height!==720||info.channels!==3)throw Error('Unexpected frame format');
    const means={};
    for(const [name,[x,y,w,h]] of Object.entries(patches)){
      let sum=0;
      for(let j=y;j<y+h;j++)for(let i=x;i<x+w;i++){
        const p=(j*info.width+i)*3;
        sum+=.2126*data[p]+.7152*data[p+1]+.0722*data[p+2];
      }
      means[name]=sum/(w*h);
    }
    return means;
}
const direct=await measure('standard','direct');
console.log('Upward only, ceiling/wall:',direct.ceiling.toFixed(2),direct.wall.toFixed(2));
for(const mode of ['standard','high']){
  const frames=await Promise.all(['off','on','off-again'].map(state=>measure(mode,state)));
  for(const key of Object.keys(patches)){
    const [off,on,after]=frames.map(frame=>frame[key]);
    console.log(mode,key,...[off,on,after].map(n=>n.toFixed(2)));
    if(key==='wall' && (on-direct.wall<10 || direct.ceiling-direct.wall<10)){
      console.error('No clear indirect contribution above the upward-only control:',mode);
      process.exitCode=1;
    }
    if(on-Math.max(off,after)<5||Math.abs(off-after)>Math.max(4,(on-off)*.15)){
      console.error('Insufficient change or unstable baseline:',mode,key);
      process.exitCode=1;
    }
  }
}
