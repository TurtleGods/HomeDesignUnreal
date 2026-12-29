import test from 'node:test';
import assert from 'node:assert/strict';
import {grade,weights,overlaps,prefer} from './quality.mjs';
import {Budget,Models} from './ai.mjs';
import {work} from './agent.mjs';
import {construct} from './functions.mjs';


const score=n=>({...weights,silhouette:n-70,fix:'修正桌腳',unknown:'背面'});
const box=i=>"const m=material();box({material:m,name:'part"+i+"',size:[400,300,200],center:[0,150,0]});";
test('invalid scores, bad geometry and ties cannot replace the incumbent',()=>{
  for(const x of [null,score(101),score(79.5),{...score(80),fix:''}])assert.throws(()=>grade(x));
  const v={sheet:true,review:grade(score(80)),notes:[],problems:[]};
  assert.equal(prefer({...v},v),v);
  assert.equal(prefer({...v,review:grade(score(95)),problems:['size']},v),v);
});
test('deep solid overlap is advisory, a shallow joint is allowed',async()=>{
  for(const x of [5,399]){
    const built=await construct(box(1)+box(2).split(';')[1].replace('[0,150','['+x+',150'),[400+x,300,200]);
    assert.equal(overlaps(built.checked.meshes).length,x===5?1:0);
  }
});

async function simulate(quality,scores,limit=1){
  let index=0;
  const requests=[],events=[],budget=new Budget(limit);
  const fetcher=async(_,o)=>{
    const body=JSON.parse(o.body);requests.push(body);
    const call=(name,args)=>({type:'function_call',name,arguments:JSON.stringify(args),call_id:name});
    let output;
    if(body.tools){
      if(index++===0)output=[call('plan',{items:['a','b','c']})];
      else output=[call('write_model',{script:box(index)}),call('view_model',{target:[0,0,0]}),
        call('finish',{checklist:[1,2,3].map(()=>({done:true})),summary:'家具 '+index})];
    }else{
      const n=scores.shift();
      output=[{type:'message',content:[{type:'output_text',text:n?JSON.stringify(score(n)):'invalid'}]}];
    }
    return new Response(JSON.stringify({output,usage:{input_tokens:1000,output_tokens:body.tools&&index===2?14000:100}}));
  };
  const result=await work({quality,key:'mock',request:'桌子',model:Models.luna,photos:[Buffer.from('ref')],steps:6,
    size:[400,300,200],budget,fetcher,onStep:e=>events.push(e.tool)});
  assert.equal(result.cost,budget.spent);
  return {...result,requests,events};
}
test('detailed review is independent, sends corrections and keeps the highest score',async()=>{
  const r=await simulate(2,[76,88,84]);
  assert.equal(r.reviews,3);assert.equal(r.best.n,2);assert.equal(r.best.review.score,88);
  assert.ok(r.events.includes('repair'));
  const judge=r.requests.find(x=>!x.tools);
  assert.equal(judge.input.length,1);
  assert.equal(judge.input[0].content.filter(c=>c.type==='input_image').length,4);
  assert(!JSON.stringify(judge).includes('const m=material'));
  assert.match(JSON.stringify(r.requests.at(-2)),/修正桌腳/);
});
test('mode caps, early acceptance, malformed review, budget fallback',async()=>{
  for(const [mode,scores,count] of [[0,[],0],[1,[75],1],[2,[95],1],[2,[82,86],2],[2,[],1]]){
    const r=await simulate(mode,[...scores]);
    assert.equal(r.reviews,count);assert(r.best);assert.equal(!!r.reviewError,mode===2&&!scores.length);
  }
  const r=await simulate(2,[72],.013);
  assert(r.cost<=.013);assert.equal(r.best.review.score,72);assert.equal(r.requests.length,3);
  assert.match(r.ending??r.reviewError,/Budget|上限/);
});
