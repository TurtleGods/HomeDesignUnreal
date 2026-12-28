// The test set: 50 pack models of different kinds. Each is shown to the AI as pictures and a size, as a user
// would give them, and what the AI builds is measured against the pack model itself.
//   node bench.mjs prepare                 draw the reference pictures (free)
//   node bench.mjs run --budget 5          build what has no result yet, and stop at the budget
//     --models luna,sol,astra  --limit 10  --only sofa,chair  --steps 30  --effort medium  --max-output 16000  --redo
//   node bench.mjs report                  the comparison again, from the stored results
// --limit takes the first cases; they are ordered so that any number of them is a mix of kinds.
// The budget covers every bench run so far, as in lab.mjs. Results are in Saved/AiLab/bench.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {fileURLToPath,pathToFileURL} from 'node:url';
import sharp from 'sharp';
import {Models,Budget} from './ai.mjs';
import {work,Examples,KitExamples} from './agent.mjs';
import {toGlb,readGlb,view,compare} from './modeler.mjs';
import {Functions,needOf} from './functions.mjs';

const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..'),packs=path.join(root,'SourceAssets/model-packs');
export const home=path.join(root,'Saved/AiLab/bench');
const Kinds={
  sofa:['charcoal-sofa-228','teddy-sofa-olive-219','piped-sofa-230'],
  chair:['oak-tube-chair-525','corduroy-swivel-chair-orange-63','office-chair-cognac-64','bentwood-lounge-chair-59','shell-chair-oak-black-52','walnut-tube-armchair-56','rabbit-plywood-chair-245'],
  table:['walnut-tripod-table-67','desk-white-two-drawers-142','white-chrome-table-71','rounded-oak-table-105','pale-wood-pedestal-table-90','reference-coffee-table-oak-110','white-birch-round-table-125','round-table-oak-black-105'],
  storage:['birch-bentwood-cabinet-95','white-three-drawer-80','black-three-sided-glass-42','wardrobe-white-doors-60','storage-cabinet-white-doors-70','drawer-cabinet-white-wall-69','white-glass-cube-35','wardrobe-white-oak-268'],
  shelf:['open-shelf-black-63','warm-wood-tv-console-280','metal-wall-shelf-bracket-120','tv-stand-white-open-160','wall-shelf-oak-black-101'],
  bed:['platform-bed-oak-152','headboard-panel-oak-230'],
  lamp:['floor-lamp-blue-182','layered-silver-pendant-70','paper-globe-pendant-45','chrome-dome-pendant-16','pleated-drum-pendant-38','metal-pendant-white-38'],
  soft:['ivory-wave-curtain-275','striped-rug-black-white-240x170','reference-cushion-forest-45','reference-indoor-tree-150','daylight-roman-blind-275'],
  appliance:['silver-side-by-side-fridge-912','xiaomi-vacuum-6-pro','espresso-machine-steel-23','kettle-white-23','microwave-black-47','wall-ac-white-840']
};
// A kit example written from one of these models is kept from the AI for that model, or it could copy the answer.
const Ported={'charcoal-sofa-228':'sofa','oak-tube-chair-525':'chair','walnut-tube-armchair-56':'chair','rounded-oak-table-105':'table','bentwood-lounge-chair-59':'lounge-chair',
  'silver-side-by-side-fridge-912':'fridge','black-three-sided-glass-42':'glass-cabinet','metal-pendant-white-38':'pendant','platform-bed-oak-152':'bed','ivory-wave-curtain-275':'curtain','storage-cabinet-white-doors-70':'cabinet'};
// The older examples are the scripts that built these very models.
const hidden=Object.keys(Examples).filter(n=>!Object.hasOwn(KitExamples,n));

export function cases(){
  const found=new Map(),opens=new Set();
  for(const pack of fs.readdirSync(packs)){
    const file=path.join(packs,pack,'catalog.json');if(!fs.existsSync(file))continue;
    for(const m of JSON.parse(fs.readFileSync(file,'utf8')).models){if(m.properties?.variant_of)opens.add(m.properties.variant_of);found.set(m.id,{id:m.id,properties:m.properties,name:m.name,size:m.dimensions_m.map(v=>Math.round(v*1e4)/10),glb:path.join(packs,pack,m.file)});}
  }
  const out=[];
  for(let i=0;i<9;i++)for(const [kind,ids] of Object.entries(Kinds))if(ids[i]){
    const c=found.get(ids[i]);if(!c)throw new Error('The packs have no model '+ids[i]);
    // It must do what the pack model does.
    out.push({...c,kind,need:needOf(c.properties,opens.has(c.id)),hide:[...hidden,...(Ported[c.id]?[Ported[c.id]]:[])],folder:path.join(home,'cases',c.id)});
  }
  return out;
}
const jpeg=png=>sharp(png).jpeg({quality:88}).toBuffer();
// Three sides and a close look at the surface, as someone photographing their own furniture would take.
export async function prepare(c){
  const ref=await readGlb(fs.readFileSync(c.glb),true),h=c.size[1]/2000;
  fs.mkdirSync(c.folder,{recursive:true});
  for(const [i,v] of [{yaw:30,pitch:20,zoom:1},{yaw:90,pitch:5,zoom:1},{yaw:210,pitch:25,zoom:1},{yaw:25,pitch:15,zoom:3}].entries())
    fs.writeFileSync(path.join(c.folder,(i+1)+'.jpg'),await jpeg(await view(ref,ref,{...v,target:[0,h,0],N:768})));
}
const photos=c=>[1,2,3,4].map(i=>path.join(c.folder,i+'.jpg'));

// One case with one model. Its files go to out; the result is returned, or null when the budget ended it.
export async function attempt(c,m,{out,key,budget,fetcher,steps=30,effort='medium',maxOutput=16000,log=()=>{}}){
  const r=await work({key,model:Models[m],request:c.name,size:c.size,functions:c.need,photos:photos(c).map(f=>fs.readFileSync(f)),hide:c.hide,steps,effort,maxOutput,budget,fetcher,log});
  if(/^Budget/.test(r.ending??''))return null;
  const result={id:c.id,kind:c.kind,model:m,need:c.need,finished:r.finished,ending:r.ending,steps:r.steps,versions:r.history.length,cost:r.cost,input:r.input,output:r.output,seconds:r.seconds};
  fs.mkdirSync(out,{recursive:true});
  if(r.best){
    const def={id:c.id,name:c.name,dimensions_m:r.best.actual.map(v=>v/1000)},glb=toGlb(def,r.best.checked,r.best.raw);
    Object.assign(result,{problems:r.best.problems,notes:r.best.notes,properties:r.best.properties,triangles:r.best.triangles,summary:r.best.summary,...compare(await readGlb(fs.readFileSync(c.glb)),await readGlb(glb))});
    fs.writeFileSync(path.join(out,c.id+'.glb'),glb);fs.writeFileSync(path.join(out,c.id+'.js'),r.best.script);
    fs.writeFileSync(path.join(out,c.id+'.jpg'),await jpeg(await view(r.best.checked,r.best.raw,{yaw:30,pitch:20,zoom:1,target:[0,0,0],N:768})));
    for(const o of r.best.open??[])fs.writeFileSync(path.join(out,`${c.id}-${o.state}.jpg`),await jpeg(o.png));
  }
  fs.writeFileSync(path.join(out,c.id+'.json'),JSON.stringify(result,null,1));
  return result;
}

const stored=m=>{const dir=path.join(home,'results',m);return fs.existsSync(dir)?fs.readdirSync(dir).filter(f=>f.endsWith('.json')).map(f=>JSON.parse(fs.readFileSync(path.join(dir,f),'utf8'))):[];};
// A model counts as delivered when the AI handed it in itself, with every check passed.
export function summary(results){
  const done=results.filter(r=>r.finished),built=results.filter(r=>r.shape!==undefined),mean=(list,f)=>list.length?list.reduce((s,r)=>s+f(r),0)/list.length:NaN,cost=results.reduce((s,r)=>s+r.cost,0);
  return {tried:results.length,delivered:done.length,shape:mean(built,r=>r.shape),colour:mean(built,r=>r.colour),cost,each:cost/results.length,perDelivered:cost/done.length,seconds:mean(results,r=>r.seconds),steps:mean(results,r=>r.steps)};
}
function report(){
  const all=cases(),models=Object.keys(Models).filter(m=>stored(m).length),rows=Object.fromEntries(models.map(m=>[m,stored(m)])),esc=s=>String(s??'').replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c]);
  const pct=v=>Number.isFinite(v)?(v*100).toFixed(0)+'%':'–',usd=v=>Number.isFinite(v)?'US$'+v.toFixed(v<1?4:2):'–';
  const table=models.map(m=>{const s=summary(rows[m]);return {m,s,line:`${Models[m].id.padEnd(12)} ${String(s.delivered).padStart(2)}/${String(s.tried).padEnd(3)} shape ${pct(s.shape).padStart(4)}  colour apart ${pct(s.colour).padStart(4)}  each ${usd(s.each)}  per delivered ${usd(s.perDelivered)}  ${s.seconds.toFixed(0)} s  ${s.steps.toFixed(0)} steps`};});
  for(const t of table)console.log(t.line);
  const rel=f=>path.relative(home,f).replaceAll('\\','/');
  fs.mkdirSync(home,{recursive:true});
  fs.writeFileSync(path.join(home,'index.html'),`<!doctype html><html lang="zh-Hant"><meta charset="utf-8"><title>AI 建模測試集</title><style>body{font:14px/1.6 system-ui;margin:24px;background:#f5f5f3;color:#222}table{border-collapse:collapse;background:#fff}td,th{border:1px solid #ddd;padding:6px 10px;text-align:right;vertical-align:top}td:first-child,th:first-child{text-align:left}img{width:200px;display:block}figure{margin:0}small{color:#666}</style>
<h1>AI 建模測試集</h1><p>${all.length} 件。外形吻合度：AI 模型與原模型從五個方向看的輪廓重疊比例，100% 為完全重合。顏色差距：兩者重疊處的平均色差，0% 為相同。交付：AI 自行檢查後交出、且尺寸、結構與功能檢查全數通過。</p>
<table><tr><th>模型</th><th>交付</th><th>外形吻合度</th><th>顏色差距</th><th>每件花費</th><th>每件交付成本</th><th>平均秒數</th><th>平均步數</th><th>合計</th></tr>${table.map(({m,s})=>`<tr><td>${Models[m].id}</td><td>${s.delivered}/${s.tried}</td><td>${pct(s.shape)}</td><td>${pct(s.colour)}</td><td>${usd(s.each)}</td><td>${usd(s.perDelivered)}</td><td>${s.seconds.toFixed(0)}</td><td>${s.steps.toFixed(0)}</td><td>${usd(s.cost)}</td></tr>`).join('')}</table>
<h2>各件結果</h2><table><tr><th>物件</th><th>參考</th>${models.map(m=>`<th>${Models[m].id}</th>`).join('')}</tr>${all.map(c=>`<tr><td>${esc(c.name)}<br><small>${c.kind}　${c.size.join(' × ')} mm<br>功能：${c.need.map(f=>Functions[f].label).join('、')||'無'}</small></td><td>${fs.existsSync(photos(c)[0])?`<img src="${rel(photos(c)[0])}" alt="參考">`:'尚未準備'}</td>${models.map(m=>{const r=rows[m].find(r=>r.id===c.id),pic=path.join(home,'results',m,c.id+'.jpg');return `<td>${!r?'':`<figure>${fs.existsSync(pic)?`<img src="${rel(pic)}" alt="${m}">`:''}${(r.need??[]).map(s=>path.join(home,'results',m,`${c.id}-${s}.jpg`)).filter(f=>fs.existsSync(f)).map(f=>`<img src="${rel(f)}" alt="打開">`).join('')}<figcaption>${r.shape===undefined?'沒有模型':`外形 ${pct(r.shape)}　色差 ${pct(r.colour)}`}<br>${r.finished?'已交付':'未交付'}　${usd(r.cost)}　${r.seconds.toFixed(0)} 秒</figcaption></figure>`}</td>`;}).join('')}</tr>`).join('')}</table></html>`);
  console.log(path.join(home,'index.html'));
}

if(process.argv[1]&&import.meta.url===pathToFileURL(process.argv[1]).href){
  const [command,...rest]=process.argv.slice(2),option=(name,fallback)=>{const i=rest.indexOf('--'+name);return i<0?fallback:rest[i+1];},stop=m=>{console.error(m);process.exit(1);};
  if(command==='prepare'){
    const all=cases();for(const [i,c] of all.entries()){await prepare(c);console.log(`${i+1}/${all.length} ${c.kind} ${c.name}`);}
    report();
  }else if(command==='run'){
    const limit=Number(option('budget'));if(!(limit>0))stop('Give the most the bench may spend in US dollars, counting earlier bench runs, for example --budget 5');
    const models=option('models','luna').split(',');for(const m of models)if(!Models[m])stop('Unknown model '+m);
    const only=option('only')?.split(','),count=Number(option('limit','50')),redo=rest.includes('--redo');
    const chosen=cases().slice(0,count).filter(c=>!only||only.some(t=>c.kind===t||c.id.includes(t)));
    if(!chosen.length)stop('No case matches.');
    for(const c of chosen)if(!fs.existsSync(photos(c)[3]))stop('Run "node bench.mjs prepare" first.');
    const file=path.join(os.homedir(),'.homeform','openai-key.txt');if(!fs.existsSync(file))stop('No key. Put the OpenAI API key, alone on one line, in '+file);
    const key=fs.readFileSync(file,'utf8').replace(/^\uFEFF/,'').trim(),ledger=path.join(home,'spent.json'),before=fs.existsSync(ledger)?JSON.parse(fs.readFileSync(ledger,'utf8')).usd:0;
    const budget=new Budget(limit,before,usd=>fs.writeFileSync(ledger,JSON.stringify({usd})));
    run:for(const c of chosen)for(const m of models){
      const out=path.join(home,'results',m);
      if(!redo&&fs.existsSync(path.join(out,c.id+'.json')))continue;
      console.log(`${c.name}  ${Models[m].id}`);
      const r=await attempt(c,m,{out,key,budget,steps:Number(option('steps','30')),effort:option('effort','medium'),maxOutput:Number(option('max-output','16000')),log:console.log});
      if(!r){console.log('The budget is used up; this case was not kept and will be tried again next time.');break run;}
      console.log(`  ${r.finished?'delivered':'not delivered'}  ${r.shape===undefined?'no model':'shape '+(r.shape*100).toFixed(0)+'%'}  US$${r.cost.toFixed(4)}  spent so far US$${budget.spent.toFixed(4)}`);
    }
    report();
  }else if(command==='report')report();
  else stop('Use: prepare, run or report. See the top of bench.mjs.');
}
