// The trial: turns photos of new objects into models.
// Each object is a folder in Saved/AiLab/photos named with its size in cm, width x height x depth:
//   Saved/AiLab/photos/灰色單椅 60x80x55/front.jpg
// A details.txt beside the photos is passed on to the AI as well.
// 功能.txt beside the photos says what the object must do: sit, open, hold things and so on. "prepare" writes one to
// fill in, and an object is not built until it is answered.
//   node lab.mjs prepare                       list the objects found, and what is still to be answered
//   node lab.mjs check                         verify the key and model names (free)
//   node lab.mjs run --budget 0.2              build every object that has photos
//     --models luna,sol,astra  --only 椅  --attempts 3  --effort medium  --max-output 16000
//     --steps 30  --hide example,example      for the agent
//     --mode single                            one whole answer per attempt, without tools
//     --from script.js --feedback "..."        carry on from an earlier result; use with --only
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import sharp from 'sharp';
import {Models,Budget,build} from './ai.mjs';
import {work} from './agent.mjs';
import {toGlb} from './modeler.mjs';
import {Functions,parse,template,entries,None} from './functions.mjs';

const here=path.dirname(fileURLToPath(import.meta.url)),root=path.resolve(here,'../..'),lab=path.join(root,'Saved/AiLab');
const KeyFile=path.join(os.homedir(),'.homeform','openai-key.txt');
const photoRoot=path.join(lab,'photos');fs.mkdirSync(photoRoot,{recursive:true});
const folders=fs.readdirSync(photoRoot,{withFileTypes:true}).filter(d=>d.isDirectory()).map(d=>d.name).sort();
const cases=folders.map((folder,i)=>{
  const m=folder.match(/^(.+?)[\s_]*(\d+(?:\.\d+)?)\s*[xX×*]\s*(\d+(?:\.\d+)?)\s*[xX×*]\s*(\d+(?:\.\d+)?)\s*(?:cm)?$/),size=m?.slice(2).map(v=>Math.round(Number(v)*100)/10);
  return {id:'object-'+(i+1),folder,name:m?.[1],size:size?.every(v=>v>=10&&v<=10000)?size:null,photos:path.join(photoRoot,folder)};
});
const [command,...rest]=process.argv.slice(2),option=(name,fallback)=>{const i=rest.indexOf('--'+name);return i<0?fallback:rest[i+1];};
const stop=m=>{console.error(m);process.exit(1);};
const photosOf=c=>fs.existsSync(c.photos)?fs.readdirSync(c.photos).filter(f=>/\.(jpe?g|png|webp)$/i.test(f)).sort().slice(0,4).map(f=>path.join(c.photos,f)):[];
const answerOf=c=>path.join(c.photos,'功能.txt');
const needsOf=c=>{const f=answerOf(c);if(!fs.existsSync(f))return null;try{return parse(fs.readFileSync(f,'utf8'));}catch(e){stop(f+'\n'+e.message);}};
const say=need=>need.length?need.map(f=>Functions[f].label).join('、'):None;
function readKey(){
  if(!fs.existsSync(KeyFile))stop('No key. Put the OpenAI API key, alone on one line, in '+KeyFile);
  const key=fs.readFileSync(KeyFile,'utf8').replace(/^\uFEFF/,'').trim();
  if(!/^sk-[\w-]{20,}$/.test(key))stop('The file does not hold an OpenAI API key: '+KeyFile);
  return key;
}
const esc=s=>String(s??'').replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c]);

if(command==='prepare'){
  if(!cases.length)console.log('No objects yet. Add folders in '+photoRoot);
  for(const c of cases){
    if(c.name&&!fs.existsSync(answerOf(c)))fs.writeFileSync(answerOf(c),'\uFEFF'+template(c.name));
    const need=c.name?needsOf(c):null;
    console.log(`${photosOf(c).length} photo(s)  ${c.size?`${c.name}  ${c.size.join(' x ')} mm`:'no usable size in the folder name'}  ${need?'功能：'+say(need):'功能尚未填寫：'+answerOf(c)}`);
  }
}else if(command==='check'){
  const key=readKey();
  for(const m of Object.values(Models)){
    const r=await fetch('https://api.openai.com/v1/models/'+m.id,{headers:{Authorization:'Bearer '+key}});
    console.log(m.id,r.ok?'available':r.status===401?'the key was refused':r.status===404?'not available to this key':'answered '+r.status);
  }
}else if(command==='run'){
  const limit=Number(option('budget'));if(!(limit>0))stop('Give the most this trial may spend in US dollars, for example --budget 0.2');
  const models=option('models','luna').split(',');for(const m of models)if(!Models[m])stop('Unknown model '+m);
  const attempts=Number(option('attempts','3')),wanted=option('only');
  if(!Number.isInteger(attempts)||attempts<1||attempts>5)stop('--attempts is 1 to 5');
  const chosen=cases.filter(c=>c.size&&(!wanted||c.folder.includes(wanted))&&photosOf(c).length);
  if(!chosen.length)stop('No object has both photos and a size. Run "node lab.mjs prepare" to see what was found.');
  for(const c of chosen){c.need=needsOf(c);if(!c.need)stop(`「${c.name}」還沒說明需要哪些功能。請執行 node lab.mjs prepare，再填寫 ${answerOf(c)}`);}
  // One answer at a time is the older way; the agent chooses its own steps.
  const single=option('mode','agent')==='single';
  const from=option('from'),start=from&&{script:fs.readFileSync(from,'utf8'),feedback:option('feedback')};
  if(start&&!single)stop('--from needs --mode single.');
  if(start&&chosen.length!==1)stop('--from continues one object; choose it with --only.');
  const key=readKey(),stamp=new Date().toISOString().replace(/[:.]/g,'-').slice(0,19),out=path.join(lab,'runs',stamp);
  fs.mkdirSync(path.join(out,'pack/models'),{recursive:true});
  // The limit covers every run so far, not only this one.
  const ledger=path.join(lab,'spent.json'),before=fs.existsSync(ledger)?JSON.parse(fs.readFileSync(ledger,'utf8')).usd:0;
  const budget=new Budget(limit,before,usd=>fs.writeFileSync(ledger,JSON.stringify({usd})));
  const rows=[],pack=[];
  const report=()=>fs.writeFileSync(path.join(out,'index.html'),`<!doctype html><html lang="zh-Hant"><meta charset="utf-8"><title>AI 建模試作</title><style>body{font:15px/1.6 system-ui;margin:24px;background:#f5f5f3;color:#222}section{background:#fff;padding:16px;margin:0 0 20px;border-radius:8px}.r{display:flex;flex-wrap:wrap;gap:16px}figure{margin:0;width:360px}img{width:100%;border:1px solid #ddd}.p img{width:220px}</style><h1>AI 建模試作</h1><p>累計花費 US$${budget.spent.toFixed(3)}，上限 US$${limit}</p>${chosen.filter(c=>c.jpegs).map(c=>`<section><h2>${esc(c.name)}</h2><p>寬 ${c.size[0]} × 高 ${c.size[1]} × 深 ${c.size[2]} mm　功能：${esc(say(c.need))}</p><p class="p">${c.jpegs.map((_,i)=>`<img src="${c.id}-photo${i}.jpg" alt="照片 ${i+1}">`).join(' ')}</p><div class="r">${rows.filter(r=>r.c===c).map(r=>`<figure>${r.best?`<img src="${c.id}-${r.m}.png" alt="${r.m}">${(r.best.open??[]).map(o=>`<img src="${c.id}-${r.m}-${o.state}.png" alt="${o.state}">`).join('')}`:'<p>沒有成功的模型</p>'}<figcaption><b>${Models[r.m].id}</b><br>US$${r.cost.toFixed(4)}，${r.seconds.toFixed(0)} 秒，${r.steps?r.steps+' 步，':''}${r.history.length} 版，輸出 ${r.output} token<br>${r.steps&&!r.finished?'<b>未完成檢查：'+esc(r.ending)+'</b><br>':''}${r.best?`採用第 ${r.best.n} 版，${r.best.triangles} 個三角形<br>${esc(r.best.problems.join(' ')||'尺寸檢查通過')}<br>${esc(r.best.notes.join(' '))}<br>${esc(r.best.summary)}`:esc(r.history.at(-1)?.failure)}</figcaption></figure>`).join('')}</div></section>`).join('')}</html>`);
  for(const c of chosen){
    // Upright, smaller, and without the location and camera data a phone adds.
    c.jpegs=await Promise.all(photosOf(c).map(f=>sharp(f).rotate().flatten({background:'#fff'}).resize(1280,1280,{fit:'inside',withoutEnlargement:true}).jpeg({quality:85}).toBuffer()));
    c.jpegs.forEach((b,i)=>fs.writeFileSync(path.join(out,`${c.id}-photo${i}.jpg`),b));
    console.log(c.name);
    for(const m of models){
      console.log(' '+Models[m].id);
      const result=await (single?build:work)({key,model:Models[m],request:c.name+(fs.existsSync(path.join(c.photos,"details.txt"))?"\n"+fs.readFileSync(path.join(c.photos,"details.txt"),"utf8").trim():""),size:c.size,functions:c.need,photos:c.jpegs,attempts,steps:Number(option('steps','30')),hide:(option('hide')??'').split(','),effort:option('effort','medium'),maxOutput:Number(option('max-output','16000')),start,budget,log:console.log});
      if(result.transcript)fs.writeFileSync(path.join(out,`${c.id}-${m}-steps.json`),JSON.stringify({plan:result.plan,finished:result.finished,ending:result.ending,steps:result.transcript},null,1));
      rows.push({c,m,...result});
      for(const h of result.history)if(h.script)fs.writeFileSync(path.join(out,`${c.id}-${m}-${h.n}.js`),h.script);
      if(result.best){
        const id=`${c.id}-${m}`;
        fs.writeFileSync(path.join(out,id+'.png'),result.best.sheet);
        for(const o of result.best.open??[])fs.writeFileSync(path.join(out,`${id}-${o.state}.png`),o.png);
        for(const {def,part} of entries(id,`${c.name}（${m}）`,result.best)){fs.writeFileSync(path.join(out,'pack',def.file),toGlb(def,part.checked,part.raw));pack.push(def);}
        fs.writeFileSync(path.join(out,'pack/catalog.json'),JSON.stringify({format:'homeform-model-pack-v1',id:'homeform-ai-lab',version:'0.1.0',name:'AI 建模試作',models:pack},null,2));
      }
      report();
    }
  }
  console.log(`\nSpent so far US$${budget.spent.toFixed(4)}\n${path.join(out,'index.html')}`);
}else stop('Use: prepare, check or run. See the top of lab.mjs.');
