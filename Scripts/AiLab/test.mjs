// Offline checks: nothing here contacts OpenAI.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {run,check,toGlb,readGlb,preview} from './modeler.mjs';
import {Models,Budget,ask,build,Guide} from './ai.mjs';
import {Library} from './library.mjs';
import {work,Examples,KitExamples} from './agent.mjs';
import {compare} from './modeler.mjs';
import {cases,prepare,attempt,summary} from './bench.mjs';
import os from 'node:os';
import path from 'node:path';
import sharp from 'sharp';

export const Lamp=`
const steel=material({name:'steel',color:[.5,.5,.52],roughness:.3,metallic:1});
const oak=material({name:'oak',color:[.45,.26,.12],roughness:.55});
const cloth=material({name:'cloth',color:[.05,.09,.2],roughness:.9});
box({name:'top',material:oak,size:[800,30,500],center:[0,485,0],radius:4});
const leg=box({name:'leg',material:oak,size:[40,472,40],center:[360,236,210],radius:5});
leg.mirror('x');leg.mirror('z');leg.mirror('x').mirror('z');
tube({name:'rail',material:steel,path:[[-350,120,-205],[-350,120,205],[350,120,205],[350,120,-205]],radius:8,bend:60,closed:true});
lathe({name:'vase',material:steel,profile:[[40,499],[70,560],[30,660],[45,700]],center:[200,0,0]});
cushion({name:'pad',material:cloth,size:[300,60,300],center:[-150,529,0],radius:25,crown:12});
extrude({name:'plate',material:steel,outline:[[-60,0],[60,0],[60,20],[0,20],[0,60],[-60,60]],depth:12,center:[0,410,235],bevel:2});
`;
const size=[800,700,500];

test('every kind of part is a closed solid of the requested size',async()=>{
  const raw=await run(Lamp),c=check(raw,size);
  assert.deepEqual(c.problems,[]);
  assert.deepEqual(c.notes.filter(n=>n.includes('closed')),[]);
  assert.equal(c.meshes.length,10);
  const def={id:'t',name:'t',dimensions_m:[.8,.7,.5]},back=await readGlb(toGlb(def,c,raw));
  assert.equal(back.meshes.length,10);
  for(const m of back.meshes)for(let i=0;i<m.ind.length;i+=3){
    const [a,b,d]=[0,1,2].map(k=>m.pos[m.ind[i+k]]),u=b.map((x,k)=>x-a[k]),v=d.map((x,k)=>x-a[k]);
    const n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]],s=m.norm[m.ind[i]];
    assert(n[0]*s[0]+n[1]*s[1]+n[2]*s[2]>0,m.name+' normal');
  }
  fs.mkdirSync(new URL('../../Saved/AiLab/',import.meta.url),{recursive:true});
  fs.writeFileSync(new URL('../../Saved/AiLab/selftest.png',import.meta.url),await preview(c,raw));
});
test('upholstery is closed, exact and turned to its axis',async()=>{
  for(const [axis,size] of [['x',[240,560,950]],['y',[900,150,650]],['z',[900,450,220]]]){
    const c=check(await run(`upholstered({name:'u',material:material(),size:[${size}],center:[0,${size[1]/2},0],axis:'${axis}',crown:30})`),size);
    assert.deepEqual([c.problems,c.notes],[[],[]],axis);
  }
});
test('a low part with nothing under it is reported',async()=>{
  const base="const m=material();box({name:'base',material:m,size:[1800,300,800],center:[0,150,0]});box({name:'arm',material:m,size:[240,560,800],center:[1020,320,0]});",whole=[2040,600,800];
  assert.match(check(await run(base),whole).problems.join(),/"arm" hangs 40 mm/);
  assert.deepEqual(check(await run(base+"box({name:'foot',material:m,size:[60,45,60],center:[1020,22.5,0]})"),whole).problems,[]);
});
test('an earlier script is continued with what the user said',async()=>{
  let body;const r=await build({key:'k',model:Models.luna,request:'x',size,photos:[],attempts:1,budget:new Budget(1),start:{script:Lamp,feedback:'softer'},fetcher:async(u,o)=>{body=o.body;return reply({supported:true,summary:'s',script:Lamp});}});
  assert.equal(r.best.n,1);assert.match(body,/asked for: softer/);assert.match(body,/data:image\/png/);
});
test('a script can design its own surface, and a tile that does not repeat is reported',async()=>{
  const cloth=(extra='')=>`const t=texture({name:'weave',size:96,pixels:512,pixel:(u,v)=>{const a=Math.sin(2*Math.PI*48*u),b=Math.sin(2*Math.PI*48*v),k=.05+.03*fbm(u,v,24,24,3)${extra};return {color:[k,k,k*1.1],height:.15*(a*b),roughness:.9};}});
    box({name:'cloth',material:material({name:'cloth',texture:t}),size:[400,300,200],center:[0,150,0]}).grain('y');`;
  const raw=await run(cloth()),c=check(raw,[400,300,200]);assert.deepEqual(c.problems,[]);
  const glb=toGlb({id:'t',name:'t',dimensions_m:[.4,.3,.2]},c,raw),g=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
  assert.equal(g.images.length,3);assert.equal(g.materials[0].normalTexture.index,1);assert.equal(g.materials[0].pbrMetallicRoughness.metallicRoughnessTexture.index,2);
  fs.writeFileSync(new URL('../../Saved/AiLab/selftest-texture.png',import.meta.url),await preview(c,raw));
  assert.match(check(await run(cloth('+u*.5')),[400,300,200]).problems.join(),/does not repeat/);
});
test('a library material is used at its true size and dyed to the colour asked for',{skip:!Library.length},async()=>{
  const id=(Library.find(m=>m.id==='olive-weave')??Library[0]).id,box="box({name:'cloth',material:material({name:'cloth',texture:t}),size:[400,300,200],center:[0,150,0]});";
  const own=await run(`const t=library({id:'${id}'});`+box),dyed=await run(`const t=library({id:'${id}',color:[.05,.1,.2],scale:.5});`+box);
  const mean=t=>t.levels.at(-1).c;
  assert.equal(own.textures[0].size,dyed.textures[0].size*2);
  [.05,.1,.2].forEach((v,j)=>assert(Math.abs(mean(dyed.textures[0])[j]-v)<v*.15,'channel '+j+' is '+mean(dyed.textures[0])[j]));
  assert.deepEqual(check(own,[400,300,200]).problems,[]);
  await assert.rejects(run("library({id:'nothing'})"),/no library material/);
  assert.match(Guide,new RegExp("'"+id+"'"));
});
test('wrong sizes and floating parts are reported',async()=>{
  const c=check(await run(`const m=material();box({name:'a',material:m,size:[100,100,100],center:[0,50,0]});box({name:'far',material:m,size:[10,10,10],center:[0,300,0]});`),[100,100,100]);
  assert.match(c.problems.join(),/height \(Y\) is 305/);assert.match(c.notes.join(),/far/);
});
test('the interpreter gives a script no way out and stops runaway ones',async()=>{
  for(const name of ['process','require','fetch','setTimeout','console','WebAssembly'])
    await assert.rejects(run(`if(typeof ${name}==='undefined')throw new Error('absent');`),/absent/,name);
  await assert.rejects(run(`import('fs').then(()=>{});throw new Error('after')`),/after|import/);
  await assert.rejects(run('while(true){}',{seconds:1}),/longer than 1/);
  await assert.rejects(run('const a=[];while(true)a.push(new Array(1e5).fill(1));',{seconds:5,megabytes:32}),/memory|longer/);
  await assert.rejects(run('box({size:[1,NaN,1]})'),/finite/);
});
const reply=(answer,usage={input_tokens:1000,output_tokens:2000})=>new Response(JSON.stringify({status:'completed',output:[{type:'message',content:[{type:'output_text',text:JSON.stringify(answer)}]}],usage}),{status:200});
test('a failing script is sent back, and the best attempt is kept',async()=>{
  const seen=[],scripts=['nonsense(',Lamp,"throw new Error('worse')"];
  const fetcher=async(url,o)=>{seen.push(JSON.parse(o.body));return reply({supported:true,summary:'s',script:scripts[seen.length-1]});};
  const budget=new Budget(5),r=await build({key:'k',model:Models.astra,request:'x',size,photos:[Buffer.from('a')],budget,fetcher});
  assert.equal(r.best.n,2);assert.equal(seen.length,3);
  assert.match(JSON.stringify(seen[1]),/It failed/);assert.match(JSON.stringify(seen[2]),/data:image\/png/);
  assert.equal(seen[0].store,false);
  assert(Math.abs(budget.spent-3*.11)<1e-9);
});
test('the budget stops a request before it is sent, and a lost one is counted in full',async()=>{
  let sent=0;const content=[{type:'input_text',text:'x'}];
  await assert.rejects(ask({key:'k',model:Models.astra,content,budget:new Budget(.5),fetcher:async()=>{sent++;}}),/Budget/);
  assert.equal(sent,0);
  const lost=new Budget(5);
  await assert.rejects(ask({key:'k',model:Models.astra,content,budget:lost,fetcher:async()=>{throw new TypeError('x');}}),/No answer/);
  assert(lost.spent>.8);
});
test('something that is not a household object ends the attempt',async()=>{
  const r=await build({key:'k',model:Models.luna,request:'weather',size,photos:[],budget:new Budget(1),fetcher:async()=>reply({supported:false,summary:'不是物件',script:''})});
  assert.equal(r.best,null);assert.equal(r.history.length,1);
});

const step=(...calls)=>new Response(JSON.stringify({output:[{type:'reasoning',id:'r',encrypted_content:'e',summary:[]},...calls.map(([name,args],i)=>({type:'function_call',id:'f'+i,call_id:'c'+i,name,arguments:JSON.stringify(args)}))],usage:{input_tokens:1000,output_tokens:100}}),{status:200});
test('the agent looks, plans, builds, corrects and may only hand in what it has checked',async()=>{
  const photo=await sharp({create:{width:300,height:200,channels:3,background:'#808080'}}).jpeg().toBuffer(),bad=Lamp.replace('[800,30,500]','[700,30,500]').replaceAll('360,236','310,236');
  const look=['view_model',{yaw:30,pitch:20,zoom:4,target:[0,480,0]}],good=[{done:true,seen:'a'},{done:true,seen:'b'},{done:true,seen:'c'}],end=list=>['finish',{summary:'完成',checklist:list}];
  const script=[
    [['write_model',{script:bad}]],[['view_photo',{photo:1,region:[0,0,.5,.5]}],['measure_color',{source:'photo1',region:[0,0,1,1]}]],[['view_photo',{photo:9,region:[0,0,1,1]}]],
    [['plan',{items:['top','legs','vase']}],['read_example',{name:'build_tripod_table'}]],[['read_example',{name:'../../../x'}],['read_example',{name:'build_clock'}]],[['write_model',{script:bad}]],[end(good)],
    [['edit_model',{edits:[{old:'not there',new:'x'}]}]],[['edit_model',{edits:[{old:'[700,30,500]',new:'[800,30,500]'},{old:'310,236',new:'360,236'}]}]],
    [end(good)],[look,['measure_color',{source:'model',region:[.4,.4,.6,.6]}]],[end([good[0],{done:false,seen:'x'},good[2]])],[end(good)]];
  const sent=[],r=await work({key:'k',model:Models.luna,request:'x',size,photos:[photo],hide:['build_clock'],budget:new Budget(1),fetcher:async(u,o)=>{sent.push(JSON.parse(o.body));return step(...script[sent.length-1]);}});
  const said=r.transcript.map(x=>x.result);
  assert.equal(r.finished,true,r.ending);assert.equal(r.steps,13);assert.equal(r.best.n,2);assert.equal(r.best.summary,'完成');
  assert.match(said[0],/plan first/);assert.match(said[2],/\[0\.2/);assert.match(said[3],/There are 1 photos/);assert.match(said[5],/Reference only/);
  assert.match(said[6],/no such example/);assert.match(said[7],/no such example/);assert.match(said[8],/width/);assert.match(said[9],/Not accepted. Fix/);
  assert.match(said[10],/occurs 0 times/);// Lamp mirrors the same leg across X twice. This should warn without blocking the handoff.
  assert.match(said[11],/Possible deep overlap: leg \/ leg/);assert.match(said[12],/view_model first/);assert.match(said[15],/Fix these:\nlegs/);
  assert(sent.at(-1).input.some(i=>i.type==='reasoning'));assert(sent.at(-1).input.some(i=>i.type==='function_call_output'&&Array.isArray(i.output)&&i.output[1].type==='input_image'));
  for(const name of Object.keys(Examples))assert(fs.existsSync(new URL(Object.hasOwn(KitExamples,name)?'./examples/'+name+'.js':'../AssetBuilders/'+name+'.mjs',import.meta.url)),name);
});
test('the agent is told once about loose parts before it may hand in',async()=>{
  const loose=Lamp+"box({name:'far',material:steel,size:[10,10,10],center:[0,250,0]});",look=['view_model',{yaw:0,pitch:0,zoom:1,target:[0,0,0]}],end=['finish',{summary:'s',checklist:[0,1,2].map(()=>({done:true,seen:'x'}))}];
  let i=0;const script=[[['plan',{items:['a','b','c']}]],[['write_model',{script:loose}],look],[end],[end]];
  const r=await work({key:'k',model:Models.luna,request:'x',size,photos:[],budget:new Budget(1),fetcher:async()=>step(...script[i++])});
  assert.match(r.transcript[3].result,/far/);assert.equal(r.finished,true);assert.equal(r.steps,4);
});
test('the agent stops at its step limit and at its budget, keeping the best model',async()=>{
  let i=0;const fetcher=async()=>step(...[[['plan',{items:['a','b','c']}]],[['write_model',{script:Lamp}]]][i++]??[['view_model',{yaw:0,pitch:0,zoom:1,target:[0,0,0]}]]);
  const r=await work({key:'k',model:Models.luna,request:'x',size,photos:[],steps:4,budget:new Budget(1),fetcher});
  assert.equal(r.finished,false);assert.equal(r.steps,4);assert.equal(r.best.n,1);assert.match(r.ending,/ran out/);
  const poor=await work({key:'k',model:Models.astra,request:'x',size,photos:[],budget:new Budget(.1),fetcher});
  assert.equal(poor.best,null);assert.match(poor.ending,/Budget/);
});

const solid=async(script,size)=>{const raw=await run('material();'+script),c=check(raw,size);assert.deepEqual([c.problems,c.notes],[[],[]],script.slice(0,60));return {raw,c};};
test('bars, sheets and outlines with holes are closed solids of the stated size',async()=>{
  await solid("sweep({path:[[0,0,0],[0,700,0]],width:40,thickness:20,radius:3})",[40,700,20]);
  await solid("sweep({path:[[0,700,0],[0,0,0]],width:40,thickness:40,taper:[1,.5]})",[40,700,40]);
  // A leaning leg that is cut level stands on the floor and stops at the height of its path.
  await solid("sweep({path:[[0,700,0],[80,0,60]],width:40,thickness:40,radius:4,level:true})",[119,700,99.4]);
  await solid("tube({path:[[0,700,0],[80,0,60]],radius:15,level:true})",[110.2,700,90.2]);
  await solid("sweep({path:[[-300,0,0],[-300,400,0],[300,400,0],[300,0,0]],width:50,thickness:20,bend:80})",[620,410,50]);
  await solid("sweep({path:[[-300,10,-200],[300,10,-200],[300,10,200],[-300,10,200]],width:20,thickness:20,closed:true,wide:[0,1,0]})",[620,20,420]);
  await solid("sheet({thickness:10,steps:[8,8],point:(u,v)=>[(2*u-1)*200,5,(2*v-1)*150]})",[400,10,300]);
  await solid("sheet({thickness:4,steps:[48,6],closeU:true,point:(u,v)=>[150*Math.cos(2*Math.PI*u),300*v,150*Math.sin(2*Math.PI*u)]})",[304,300,304]);
  // The volume of a frame is its outline less its window.
  const {c}=await solid("extrude({outline:roundedRect(600,400,1),holes:[roundedRect(500,300,1),],depth:20,center:[0,200,0]})",[600,400,20]),m=c.meshes[0];
  let volume=0;for(let i=0;i<m.ind.length;i+=3){const [a,b,d]=[0,1,2].map(k=>m.pos[m.ind[i+k]]);volume+=(a[0]*(b[1]*d[2]-b[2]*d[1])+a[1]*(b[2]*d[0]-b[0]*d[2])+a[2]*(b[0]*d[1]-b[1]*d[0]))/6;}
  assert(Math.abs(volume*1e9-(600*400-500*300)*20)<4000,String(volume*1e9));
  await solid("extrude({outline:roundedRect(600,400,20),holes:[roundedRect(200,300,10).map(([x,y])=>[x-150,y]),roundedRect(200,300,10).map(([x,y])=>[x+150,y])],depth:20,bevel:4,center:[0,200,0]})",[600,400,20]);
  await assert.rejects(run("material();extrude({outline:roundedRect(100,100,1),holes:[roundedRect(50,50,1).map(([x,y])=>[x+500,y])],depth:5})"),/hole/);
  await solid("upholstered({size:[600,150,500],center:[0,75,0],wrinkle:10,crown:25})",[600,150,500]);
});
test('ready-made surfaces repeat, keep the colour asked for and follow a bent bar',async()=>{
  const color=[.3,.2,.1];
  for(const kind of ['weave','corduroy','fleece','leather','wood','stone','brushed']){
    const raw=await run(`box({size:[100,100,100],center:[0,50,0],material:material({texture:surface({kind:'${kind}',color:[${color}]})})})`),t=raw.textures[0];
    assert.equal(t.seam,false,kind);
    const mean=[0,1,2].map(j=>{let s=0;for(let o=j;o<t.rgb.length;o+=3)s+=(t.rgb[o]/255)**2.2;return s/(t.n*t.n);});
    mean.forEach((v,j)=>assert(Math.abs(v-color[j])<color[j]*.15+.01,kind+' '+mean));
  }
  await assert.rejects(run("surface({kind:'paper'})"),/kind must be one of/);
  // The material is laid along the whole length of the path, so the grain turns the corner with it.
  const raw=await run("material();sweep({path:[[0,0,0],[0,500,0],[400,500,0]],width:40,thickness:20,bend:60})"),m=raw.meshes[0],along=m.rest.map(p=>p[m.along]);
  assert(Math.abs(Math.max(...along)-Math.min(...along)-(900-2*60+Math.PI*60/2))<3);
  // A part that is moved or turned keeps its material; one that is reshaped gets it laid afresh.
  const turned=(await run("material();box({size:[100,20,600],center:[0,10,0]}).rotate([0,90,0]).translate([0,50,0])")).meshes[0];
  assert(Math.max(...turned.rest.map(p=>p[2]))>299&&Math.max(...turned.pos.map(p=>p[0]))>299);
});
test('glass and glowing materials reach the GLB, and its textures are read back',async()=>{
  const raw=await run("box({size:[100,100,100],center:[0,50,0],material:material({color:[.5,.6,.6],opacity:.25})});box({size:[50,50,50],center:[0,25,0],material:material({color:[1,.8,.5],glow:4})});box({size:[100,10,100],center:[0,105,0],material:material({texture:surface({kind:'wood',color:[.5,.3,.1]})})}).grain('x')"),c=check(raw,[100,110,100]);
  const glb=toGlb({id:'t',name:'t',dimensions_m:[.1,.11,.1]},c,raw),g=JSON.parse(glb.subarray(20,20+glb.readUInt32LE(12)));
  assert.equal(g.materials[0].alphaMode,'BLEND');assert.equal(g.materials[0].pbrMetallicRoughness.baseColorFactor[3],.25);
  assert.deepEqual(g.materials[1].emissiveFactor,[1,.8,.5]);assert.equal(g.materials[1].extensions.KHR_materials_emissive_strength.emissiveStrength,4);assert.deepEqual(g.extensionsUsed,['KHR_materials_emissive_strength']);
  const back=await readGlb(glb,true);
  assert.equal(back.materials[0].opacity,.25);assert.equal(back.materials[1].glow,1);assert(Math.abs(back.textures[0].size-720)<8,String(back.textures[0].size));
});
test('two models are compared by outline and colour',async()=>{
  const glb=async(script,size)=>{const raw=await run(script),c=check(raw,size);return readGlb(toGlb({id:'t',name:'t',dimensions_m:size.map(v=>v/1000)},c,raw));};
  const table=await glb(Lamp,size),same=compare(table,table);
  assert(same.shape>.999&&same.colour<.001);
  const block=compare(table,await glb("box({size:[800,700,500],center:[0,350,0],material:material({color:[.45,.26,.12]})})",size));
  assert(block.shape>.1&&block.shape<.6,String(block.shape));
  const red=compare(table,await glb(Lamp.replaceAll('[.45,.26,.12]','[.8,.02,.02]'),size));
  assert(red.shape>.999&&red.colour>block.colour&&red.colour>.05,JSON.stringify([red,block]));
});
test('the test set has 50 different models, and a case is built, scored and stored',async()=>{
  const all=cases();assert.equal(all.length,50);assert.equal(new Set(all.map(c=>c.id)).size,50);
  assert.equal(new Set(all.slice(0,9).map(c=>c.kind)).size,9);
  for(const c of all){assert(fs.existsSync(c.glb),c.id);assert(c.size.every(v=>v>0));assert(c.hide.includes('build_tripod_table'));}
  const c=all.find(c=>c.id==='charcoal-sofa-228');assert(c.hide.includes('sofa'));
  await prepare(c);
  const script=fs.readFileSync(new URL('./examples/sofa.js',import.meta.url),'utf8'),out=fs.mkdtempSync(path.join(os.tmpdir(),'bench-'));
  let i=0;const steps=[[['plan',{items:['a','b','c']}],['read_example',{name:'sofa'}]],[['write_model',{script}]],[['view_model',{yaw:30,pitch:20,zoom:1,target:[0,400,0]}]],[['finish',{summary:'s',checklist:[0,1,2].map(()=>({done:true,seen:'x'}))}]]];
  let photos=0;const r=await attempt(c,'luna',{out,key:'k',budget:new Budget(1),fetcher:async(u,o)=>{if(!i)photos=o.body.split('data:image/jpeg').length-1;return step(...steps[i++]);}});
  assert.equal(photos,4);assert.equal(r.finished,true,r.ending);assert(r.shape>.85&&r.colour<.1,JSON.stringify(r));
  for(const ext of ['json','glb','js','jpg'])assert(fs.existsSync(path.join(out,c.id+'.'+ext)),ext);
  // The example written from this model is withheld from the AI.
  const stored=JSON.parse(fs.readFileSync(path.join(out,c.id+'.json'),'utf8'));assert.equal(stored.steps,4);
  const s=summary([r,{...r,finished:false,shape:undefined,cost:r.cost}]);assert.equal(s.delivered,1);assert(Math.abs(s.perDelivered-2*r.cost)<1e-12);
  assert.equal(await attempt(c,'astra',{out,key:'k',budget:new Budget(.001),fetcher:async()=>step()}),null);
  fs.rmSync(out,{recursive:true});
});
test('every kit example passes all its checks at the size it states',async()=>{
  const names=Object.keys(KitExamples);assert(names.length>=10);
  for(const name of names){
    const script=fs.readFileSync(new URL('./examples/'+name+'.js',import.meta.url),'utf8'),stated=script.split('\n')[0].match(/(\d+) x (\d+) x (\d+)/).slice(1).map(Number);
    const c=check(await run(script),stated);
    assert.deepEqual([c.problems,c.notes],[[],[]],name);assert(c.triangles<100000,name);
    c.actual.forEach((v,k)=>assert(Math.abs(v-stated[k])<5,name+' '+c.actual));
  }
});
