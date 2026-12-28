// Offline checks of the outline and measured sizes, and of building for the application.
import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import sharp from 'sharp';
import {construct,brief} from './functions.mjs';
import {make,explain,unmet} from './make.mjs';

const m="const m=material();",part=(name,size,center)=>`box({name:'${name}',material:m,size:[${size}],center:[${center}]});`;
const round=(r,s=64)=>m+`lathe({name:'top',material:m,profile:[[0,0],[${r},0],[${r},40],[0,40]],segments:${s}});`;
test('a round object must be round, whatever its box measures',async()=>{
  const form={shape:'round'};
  assert.deepEqual((await construct(round(450),[900,40,900],[],form)).problems,[]);
  assert.match((await construct(m+part('top',[900,40,900],[0,20,0]),[900,40,900],[],form)).problems.join(),/must be a circle/);
  assert.match((await construct(round(450,8),[900,40,900],[],form)).problems.join(),/circle/);
  assert.match(brief([],form),/true circle/);
});
test('an L shape has its corner on the side the user chose and nothing in front of the rest',async()=>{
  const form={shape:'l',corner:'left',main:900},size=[2600,400,1700],l=x=>m+part('main',[2600,400,900],[0,200,-400])+part('end',[900,400,800],[x,200,450]);
  assert.deepEqual((await construct(l(-850),size,[],form)).problems,[]);
  assert.equal((await construct(l(850),size,[],form)).problems.length,2);
  assert.equal((await construct(m+part('all',size,[0,200,0]),size,[],form)).problems.length,1);
  assert.match(brief([],form),/-X end/);
});
test('a thickness that was not measured is left to the AI, within reason',async()=>{
  const form={shape:'flat'};
  assert.deepEqual((await construct(m+part('a',[600,900,25],[0,450,0]),[600,900,null],[],form)).problems,[]);
  assert.match((await construct(m+part('a',[600,900,500],[0,450,0]),[600,900,null],[],form)).problems.join(),/must be thin/);
});
test('sizes the user measured are told and checked',async()=>{
  const script=m+part('base',[600,450,600],[0,225,0])+part('back',[600,400,100],[0,650,-250])+"seatAt({kind:'chair',height:450,back:-200,front:300,width:600,tilt:0});",size=[600,850,600];
  assert.deepEqual((await construct(script,size,['sit'],{seatHeight:450,seatDepth:500})).problems,[]);
  assert.match((await construct(script,size,['sit'],{seatHeight:420})).problems.join(),/420 mm above the floor, but seatAt gives 450/);
  assert.match(brief(['sit'],{seatHeight:420}),/user also measured/);assert.doesNotMatch(brief([],{seatHeight:420}),/measured/);
});

const step=(...calls)=>new Response(JSON.stringify({output:calls.map(([name,args],i)=>({type:'function_call',id:'f'+i,call_id:'c'+i,name,arguments:JSON.stringify(args)})),usage:{input_tokens:1000,output_tokens:100}}),{status:200});
const look=['view_model',{state:'closed',yaw:30,pitch:20,zoom:1,target:[0,0,0]}],good=[1,2,3].map(()=>({done:true,seen:'ok'}));
async function job(more={}){
  const home=fs.mkdtempSync(path.join(os.tmpdir(),'homeform-make-')),folder=path.join(home,'a1');
  const run=async(n,extra,replies)=>{
    const dir=path.join(folder,'run-'+n);fs.mkdirSync(dir,{recursive:true});
    await sharp({create:{width:300,height:200,channels:3,background:'#999'}}).jpeg().toFile(path.join(folder,'p.jpg')).catch(()=>{});
    fs.writeFileSync(path.join(dir,'request.json'),JSON.stringify({id:'round-table',pack:'my-a1',version:'1.0.'+n,name:'圓桌',shape:'round',size:[900,40,900],functions:[],form:{},photos:['p.jpg'],model:'luna',limit:.1,...more,...extra}));
    const sent=[];await make(dir,{key:'k',fetcher:async(u,o)=>{sent.push(o.body);const r=replies.shift();return r??new Response('{"error":{"code":"insufficient_quota","message":"x"}}',{status:429});}});
    return {dir,sent,state:JSON.parse(fs.readFileSync(path.join(dir,'state.json'),'utf8'))};
  };
  return {home,folder,run};
}
test('the application gets a pack, pictures and what it cost, and can ask for a change',async()=>{
  const {home,run}=await job();
  try{
    const a=await run(1,{},[step(['plan',{items:['a','b','c']}]),step(['write_model',{script:round(450)}],look),step(['finish',{summary:'圓桌完成',checklist:good}])]);
    assert.deepEqual([a.state.done,a.state.ok,a.state.warning,a.state.summary],[true,true,'','圓桌完成']);assert(a.state.cost>0);
    const pack=JSON.parse(fs.readFileSync(path.join(a.dir,'pack/catalog.json'),'utf8'));
    assert.deepEqual([pack.id,pack.version,pack.models[0].dimensions_m],['my-a1','1.0.1',[.9,.04,.9]]);assert(fs.existsSync(path.join(a.dir,'pack',pack.models[0].file)));assert(fs.existsSync(path.join(a.dir,a.state.views[0])));
    const change=[step(['plan',{items:['a','b','c']}]),step(['edit_model',{edits:[{old:"name:'top'",new:"name:'plate'"}]}],look),step(['finish',{summary:'改好了',checklist:good}])];
    const b=await run(2,{from:'run-1/model.js',feedback:'桌腳粗一點'},change);
    assert.equal(b.state.ok,true,b.state.text);assert.match(b.sent[0],/桌腳粗一點/);assert.match(fs.readFileSync(path.join(b.dir,'model.js'),'utf8'),/plate/);
    assert(Math.abs(JSON.parse(fs.readFileSync(path.join(home,'spent.json'),'utf8')).usd-a.state.cost-b.state.cost)<1e-9);
    // Money ran out before anything changed: not handed over as a new version.
    const c=await run(3,{from:'run-1/model.js',feedback:'x'},[]);assert.equal(c.state.ok,false);assert.match(c.state.text,/餘額不足/);assert(!fs.existsSync(path.join(c.dir,'pack')));
  }finally{fs.rmSync(home,{recursive:true,force:true});}
});
test('a model that is not finished is handed over with what is wrong with it',async()=>{
  const {home,run}=await job({steps:2});
  try{
    const r=await run(1,{},[step(['plan',{items:['a','b','c']}]),step(['write_model',{script:m+part('top',[900,40,900],[0,20,0])}])]);
    assert.equal(r.state.ok,true);assert.match(r.state.warning,/步數.*沒有通過的檢查：外形/);
  }finally{fs.rmSync(home,{recursive:true,force:true});}
});
test('problems are put in words a user can act on',()=>{
  assert.match(explain('Budget: US$1'),/上限/);assert.match(explain('OpenAI answered 401 x'),/API key/);assert.match(explain('unsupported: 這是天氣圖'),/這是天氣圖/);
  assert.deepEqual(unmet(['The width (X) is 3 mm','sit: x','Part "a" hangs']),['尺寸','功能','結構']);
});
