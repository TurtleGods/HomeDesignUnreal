// Builds a pack with one object for each function, from the kit examples, for the application's own check:
//   node functions-pack.mjs            writes Saved/AiLab/functions-pack
// Then start the application with -HomeformDesignSmoke -HomeformFunctionSmoke -HomeformPackZip=<that folder>.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {construct,entries} from './functions.mjs';
import {toGlb} from './modeler.mjs';
const here=path.dirname(fileURLToPath(import.meta.url)),out=path.resolve(here,'../../Saved/AiLab/functions-pack'),models=[];
fs.mkdirSync(path.join(out,'models'),{recursive:true});
const Vase=`// Vase, 120 x 220 x 120
lathe({name:'vase',material:material({name:'glaze',color:[.1,.2,.3],roughness:.2}),profile:[[0,0],[45,0],[60,80],[30,170],[40,220],[34,220],[24,170],[52,80],[40,8],[0,8]],segments:64});`;
const Need={chair:['sit'],cabinet:['open','support'],'clothes-rail':['rail'],hanger:['hook'],pendant:['light'],'window-screen':['left','right'],vase:['rest']};
await Promise.all(Object.entries(Need).map(async([name,need])=>{
  const script=name==='vase'?Vase:fs.readFileSync(path.join(here,'examples',name+'.js'),'utf8'),size=script.split('\n')[0].match(/(\d+) x (\d+) x (\d+)/).slice(1).map(Number),built=await construct(script,size,need);
  if(built.problems.length)throw new Error(name+': '+built.problems.join(' '));
  if(built.notes.length)console.log(name,built.notes.join(' '));
  for(const {def,part} of entries('fn-'+name,name,built)){fs.writeFileSync(path.join(out,def.file),toGlb(def,part.checked,part.raw));models.push(def);}
}));
fs.writeFileSync(path.join(out,'catalog.json'),JSON.stringify({format:'homeform-model-pack-v1',id:'homeform-ai-functions-test',version:'0.1.0',name:'功能測試',models},null,2));
console.log(out);
