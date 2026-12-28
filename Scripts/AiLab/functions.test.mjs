// Offline checks of what an object can do. Nothing here contacts OpenAI.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {Functions,None,parse,template,suggest,brief,construct,entries,needOf} from './functions.mjs';
import {Models,Budget} from './ai.mjs';
import {work} from './agent.mjs';
import {cases} from './bench.mjs';

const example=name=>{const script=fs.readFileSync(new URL('./examples/'+name+'.js',import.meta.url),'utf8');return [script,script.split('\n')[0].match(/(\d+) x (\d+) x (\d+)/).slice(1).map(Number)];};
const built=async(name,need,change)=>{const [script,size]=example(name),changed=change?change(script):script;if(change)assert.notEqual(changed,script);return construct(changed,size,need);};

test('the user must answer, in plain words, and contradictions are refused',()=>{
  assert.equal(parse(template('餐椅')),null);assert.match(template('餐椅'),/可能需要：可以坐/);
  assert.deepEqual(parse('\uFEFF# 說明\r\n可以打開\r\n可以放東西 # 層板\r\n'),['open','support']);
  assert.deepEqual(parse(None),[]);
  assert.throws(()=>parse('可以飛'),/不認得/);assert.throws(()=>parse('無\n可以坐'),/不能/);
  assert.throws(()=>parse('可以掛衣服\n可以被掛起來'),/只能選一個/);assert.throws(()=>parse('可以打開\n可以往左開'),/一起選/);
  assert.deepEqual([suggest('吊衣桿'),suggest('木衣架'),suggest('電視櫃'),suggest('紗窗')],[['rail'],['hook'],['open','support'],['left','right']]);
  for(const f of Object.keys(Functions))assert.match(brief([f]),new RegExp('- '+f+': '));
  assert.match(brief([]),/no function/);
});
test('seats are found where they are declared, and only there',async()=>{
  for(const [name,kind] of [['sofa','sofa'],['chair','chair'],['lounge-chair','chair'],['bed','bed']]){
    const b=await built(name,['sit']);assert.deepEqual(b.problems,[],name);assert.equal(b.properties.type,kind);assert.equal(b.properties.can_sit,true);
  }
  // The numbers of the pack model this sofa was written from.
  const p=(await built('sofa',['sit'])).properties;assert(Math.abs(p.seat_height_ratio-45/83)<.001&&Math.abs(p.seat_depth_ratio-60/95)<.001);
  assert.match((await built('chair',['sit'],s=>s.replace('height:466','height:560'))).problems.join(),/seatAt says the seat is 560 mm/);
  assert.match((await built('chair',['sit'],s=>s.replace(/seatAt.*\n/,''))).problems.join(),/call seatAt/);
  // What was not asked for is not passed on.
  assert.equal((await built('chair',[])).properties.can_sit,false);
});
test('surfaces that things stand on are flat, level and at the stated height',async()=>{
  const b=await built('table',['support']);assert.deepEqual(b.problems,[]);assert.equal(b.properties.type,'table');
  assert.match((await built('table',['support'],s=>s.replace('heights:[720]','heights:[720,300]'))).problems.join(),/height 300 mm/);
});
const rack=(rail,extra='')=>`const m=material({color:[.1,.1,.1]});for(const s of [-1,1])box({name:'post',material:m,size:[30,1600,400],center:[s*485,800,0]});
  tube({name:'bar',material:m,path:[[-475,1500,20],[475,1500,20]],radius:12});${extra}railAt(${rail});`;
test('a rail carries clothes along its whole length, with room below it',async()=>{
  const size=[1000,1600,400],good='{length:920,top:1512,z:20}',ok=await construct(rack(good),size,['rail']);
  assert.deepEqual(ok.problems,[]);assert.deepEqual([ok.properties.rail_length_ratio,ok.properties.rail_height_ratio,ok.properties.rail_depth_ratio],[.92,.945,.55]);
  assert.match((await construct(rack('{length:920,top:1450,z:20}'),size,['rail'])).problems.join(),/no bar/);
  assert.match((await construct(rack(good,"box({name:'shelf',material:m,size:[950,20,380],center:[0,1300,0]});"),size,['rail'])).problems.join(),/less than 400 mm/);
});
test('a hanger is carried by the underside of its hook',async()=>{
  const script=p=>`material();box({name:'bar',size:[420,20,12],center:[0,10,0]});tube({name:'hook',path:[[0,15,0],[0,60,0],[0,110,0],[40,110,0],[40,75,0]],radius:3,bend:18});hookAt([${p}]);`,size=[420,113,12];
  const ok=await construct(script('20,107,0'),size,['hook']);assert.deepEqual(ok.problems,[]);assert.equal(ok.properties.can_be_hung,true);assert(Math.abs(ok.properties.hook_y_ratio-107/113)<.001);
  assert.match((await construct(script('20,60,0'),size,['hook'])).problems.join(),/underside/);
});
test('a lamp has its light inside it and something that glows',async()=>{
  const b=await built('pendant',['light']);assert.deepEqual(b.problems,[]);assert.equal(b.properties.type,'lamp');assert.equal(b.properties.light.kind,'spot');assert.equal(b.properties.hanging.shade_diameter_m,.38);
  assert.match((await built('pendant',['light'],s=>s.replace('glow:5','glow:0'))).problems.join(),/glow/);
});
test('an object that opens becomes two catalogue models around the same place',async()=>{
  const b=await built('cabinet',['open','support']);assert.deepEqual(b.problems,[]);
  const [closed,open]=entries('c','矮櫃',b).map(e=>e.def);
  assert.equal(open.properties.variant_of,'c');assert.equal(open.id,'c-open');assert.equal(open.properties.open_label,'打開');assert.equal(closed.properties.type,'cabinet');
  assert(open.dimensions_m[2]>closed.dimensions_m[2]+.3);
  // The back of the cabinet is where it was: half the depth behind the middle, in both.
  assert(Math.abs(open.properties.variant_offset_m[2]-open.dimensions_m[2]/2+closed.dimensions_m[2]/2)<.002);
  assert.match((await built('cabinet',['open'],s=>s.replace("state==='open'?100:0",'0'))).problems.join(),/same as when closed/);
});
test('every example with a door opens it',async()=>{
  for(const [name,need] of [['fridge',['open']],['glass-cabinet',['open','support']]]){const b=await built(name,need);assert.deepEqual([b.problems,b.notes,b.others.length],[[],[],1],name);}
});
test('left and right are told apart',async()=>{
  const b=await built('curtain',['left','right']);assert.deepEqual(b.problems,[]);
  const list=entries('v','紗簾',b).map(e=>e.def.properties);assert.deepEqual(list.map(p=>p.open_direction),[undefined,'left','right']);
  assert.match((await built('curtain',['left','right'],s=>s.replace('left:-1,right:1','left:1,right:-1'))).problems.join(),/left: what opens does not move to the left.*right: what opens/);
});
const step=(...calls)=>new Response(JSON.stringify({output:calls.map(([name,args],i)=>({type:'function_call',id:'f'+i,call_id:'c'+i,name,arguments:JSON.stringify(args)})),usage:{input_tokens:1000,output_tokens:100}}),{status:200});
test('the agent is told the functions and cannot hand in before they work and have been seen',async()=>{
  const [script,size]=example('cabinet'),look=state=>['view_model',{state,yaw:30,pitch:20,zoom:1,target:[0,400,0]}],end=['finish',{summary:'s',checklist:[0,1,2].map(()=>({done:true,seen:'x'}))}];
  const answers=[[['plan',{items:['a','b','c']}]],[['write_model',{script:script.replace(/supportAt.*\n/,'')}],look('closed'),end],[['write_model',{script}],look('closed'),end],[look('left'),look('open')],[end]],sent=[];
  const r=await work({key:'k',model:Models.luna,request:'矮櫃',size,photos:[],functions:['open','support'],budget:new Budget(1),fetcher:async(u,o)=>{sent.push(JSON.parse(o.body));return step(...answers[sent.length-1]);}}),said=r.transcript.map(x=>x.result);
  assert.match(JSON.stringify(sent[0].input),/- open: It opens.*- support: Things are put on it/);
  assert.match(said[3],/call supportAt/);assert.match(said[6],/in state open/);assert.match(said[7],/no state 'left'/);assert.equal(r.finished,true,said.join('\n'));
  assert.equal(r.best.others.length,1);assert.equal(r.best.open[0].state,'open');
  // Closed sheet and open picture both went to the AI.
  assert.equal(sent[2].input.filter(i=>i.type==='function_call_output'&&Array.isArray(i.output))[0].output.filter(p=>p.type==='input_image').length,2);
});
test('the test set asks for what each pack model can do',()=>{
  const need=Object.fromEntries(cases().map(c=>[c.id,c.need]));
  assert.deepEqual(need['charcoal-sofa-228'],['sit']);assert.deepEqual(need['silver-side-by-side-fridge-912'],['open']);assert.deepEqual(need['round-table-oak-black-105'],['support']);
  assert.deepEqual(need['kettle-white-23'],['rest']);assert.deepEqual(need['metal-pendant-white-38'],['light']);assert.deepEqual(needOf(),[]);
});
