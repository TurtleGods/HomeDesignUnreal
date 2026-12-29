// Builds one object for the application, which starts this file in the background:
//   node make.mjs <run folder> [process id of the application]
// The run folder holds request.json. This writes state.json beside it while it works, a picture of each version,
// and at the end model.js and pack/, a model pack the application installs. Only the conversation with the AI
// leaves this computer; the key is read here and never written anywhere.
import fs from 'node:fs';
import {report} from './quality.mjs';
import os from 'node:os';
import path from 'node:path';
import {pathToFileURL} from 'node:url';

export const KeyFile=path.join(os.homedir(),'.homeform','openai-key.txt');
const Doing={view_photo:'正在看照片',measure_color:'正在量顏色',plan:'正在列出要做的部分',read_example:'正在參考類似的家具',view_materials:'正在挑選材質',write_model:'正在建立模型',edit_model:'正在修正模型',view_model:'正在檢查模型',finish:'正在做最後確認',decline:'正在整理結果'};
const json=f=>JSON.parse(fs.readFileSync(f,'utf8').replace(/^\uFEFF/,''));
function readKey(){
  const key=fs.existsSync(KeyFile)?fs.readFileSync(KeyFile,'utf8').replace(/^\uFEFF/,'').trim():'';
  if(!/^sk-[\w-]{20,}$/.test(key))throw new Error('No key');
  return key;
}
// What went wrong, for the person at the screen.
export function explain(e){
  e=String(e??'');
  return /^No key/.test(e)?'找不到可用的 OpenAI API key。請把 key 單獨放在一行，存成 '+KeyFile
    :/^Budget/.test(e)?'已達到這件家具的花費上限。'
    :/insufficient_quota|billing/.test(e)?'OpenAI 帳戶的餘額不足，請先到 OpenAI 儲值。'
    :/answered 401/.test(e)?'OpenAI 不接受這把 API key，請確認 key 是否仍有效。'
    :/answered 429/.test(e)?'OpenAI 目前太忙或已達使用頻率上限，請稍後再試。'
    :/answered 40[34]/.test(e)?'這把 API key 不能使用所選的 AI 模型。'
    :/No answer/.test(e)?'連不上 OpenAI，請檢查網路。'
    :/ran out/.test(e)?'AI 用完了步數，還沒做完最後確認。'
    :/unsupported: /.test(e)?'AI 認為照片不是家具或居家物品：'+e.replace(/.*unsupported: /s,'')
    :'建立時發生問題：'+e.split('\n')[0].slice(0,160);
}
// The checks that a model did not pass, by kind.
export function unmet(problems){
  const kinds=problems.map(p=>/^The (width|height|depth)|Measured by the user/.test(p)?'尺寸':/^(sit|open|left|right|support|rest|rail|hook|light)\b|^Function/.test(p)?'功能':/^Texture/.test(p)?'材質接縫':'結構');
  return [...new Set(kinds)];
}

export async function make(run,{fetcher,key}={}){
  const q=json(path.join(run,'request.json')),folder=path.dirname(run),started=Date.now();
  const state={done:false,ok:false,text:'正在準備',step:0,steps:q.steps??30,cost:0,seconds:0,preview:null,views:[],problems:[]};
  const save=more=>{
    Object.assign(state,more,{seconds:(Date.now()-started)/1000});
    // The application may be reading: replaced whole, and tried again when Windows refuses for a moment.
    const temp=path.join(run,'state.tmp');fs.writeFileSync(temp,JSON.stringify(state));
    for(let i=0;;i++)try{fs.renameSync(temp,path.join(run,'state.json'));return;}catch(e){if(i>40)throw e;Atomics.wait(new Int32Array(new SharedArrayBuffer(4)),0,0,25);}
  };
  try{
    save();
    if(q.materials)process.env.HOMEFORM_MATERIALS=q.materials;
    // Loaded after the materials folder is known, as the list of materials is part of what the AI is told.
    const [{Models,Budget},{work},{toGlb,view},{valid,entries},{default:sharp}]=await Promise.all([import('./ai.mjs'),import('./agent.mjs'),import('./modeler.mjs'),import('./functions.mjs'),import('sharp')]);
    key??=readKey();
    const model=Models[q.model??'luna'];if(!model||!(q.limit>0))throw new Error('The request is incomplete.');
    const need=valid(q.functions??[]),photos=await Promise.all(q.photos.map(f=>sharp(path.join(folder,path.basename(f))).flatten({background:'#fff'}).resize(1280,1280,{fit:'inside',withoutEnlargement:true}).jpeg({quality:88}).toBuffer()));
    const ledger=path.join(path.dirname(folder),'spent.json'),before=fs.existsSync(ledger)?json(ledger).usd:0;
    const budget=new Budget(q.limit,0,usd=>{fs.writeFileSync(ledger,JSON.stringify({usd:before+usd}));save({cost:usd,total:before+usd});});
    save({text:'AI 正在看照片與尺寸',total:before});
    const look=(part,N=640)=>view(part.checked,part.raw,{yaw:30,pitch:20,zoom:1,target:[0,0,0],N});
    const start=q.from?{script:fs.readFileSync(path.join(folder,q.from),'utf8'),feedback:q.feedback}:undefined;
    const r=await work({quality:q.quality??0,key,model,request:q.name+(q.details?'\n'+q.details:''),size:q.size,functions:need,form:q.form??{},photos,steps:state.steps,effort:q.effort??'medium',budget,fetcher,start,
      onStep:({step,tool,reviews,limit})=>save({step,text:tool==='review'?'獨立審查 '+reviews+'/'+limit:
        tool==='repair'?'正在依審查建議改善模型':tool?Doing[tool]??'正在處理':'AI 正在思考下一步'}),
      onModel:async v=>{const name=`preview-${v.n}.png`;fs.writeFileSync(path.join(run,name),await look(v));save({preview:name});}});
    fs.writeFileSync(path.join(run,'steps.json'),JSON.stringify({plan:r.plan,ending:r.ending,steps:r.transcript,selected:r.best?.n,
      candidates:r.history.map(({n,review,problems,notes})=>({n,review,problems,notes}))},null,1));
    // A change that never got further than the model it started from is no change.
    if(!r.best&&r.history.at(-1)?.problems?.length){
      save({done:true,ok:false,text:[r.ending?explain(r.ending):'','沒有通過的檢查：'+unmet(r.history.at(-1).problems).join('、')+'。未匯入家具。'].join(' ')});
      return state;
    }
    if(!r.best)throw new Error(r.history.at(-1)?.failure?.startsWith('unsupported')?r.history.at(-1).failure:r.ending??'The AI made no change.');
    if(r.best.problems.length||r.best.failure||!r.best.checked.meshes.length)throw new Error('模型未通過本機驗收。');
    save({text:'正在儲存家具'});
    const models=[],views=[];
    fs.mkdirSync(path.join(run,'pack/models'),{recursive:true});
    for(const {def,part} of entries(q.id,q.name,r.best)){fs.writeFileSync(path.join(run,'pack',def.file),toGlb(def,part.checked,part.raw));models.push(def);}
    for(const [i,part] of [r.best,...r.best.others].entries()){const name=`view-${part.state??'closed'}.png`;fs.writeFileSync(path.join(run,name),await look(part));views.push(name);}
    fs.writeFileSync(path.join(run,'model.js'),r.best.script);
    fs.writeFileSync(path.join(run,'pack/catalog.json'),JSON.stringify({format:'homeform-model-pack-v1',id:q.pack,version:q.version,name:'我的家具 · '+q.name,models},null,2));
    save({done:true,ok:true,text:'完成',views,preview:views[0],summary:r.best.summary,size:r.best.actual,qualityReport:report(r.best,r.reviews,r.limit),suggestion:r.best.review?.fix??'',
      warning:[r.finished?'':explain(r.ending),r.reviewError,
        r.best.notes.some(n=>n.includes('Separate'))?'請確認分離的零件是否需要連接。':'',
        r.best.notes.some(n=>n.includes('closed solid'))?'部分表面未封閉，請確認外觀。':'',
        r.best.notes.some(n=>n.includes('overlap'))?'部分零件可能重疊，請確認接合處。':''].filter(Boolean).join(' ')});
  }catch(e){save({done:true,ok:false,text:explain(e.message)});}
  return state;
}

if(process.argv[1]&&import.meta.url===pathToFileURL(process.argv[1]).href){
  const owner=Number(process.argv[3]);
  // Nothing more is asked of the AI once the application is gone.
  if(owner)setInterval(()=>{try{process.kill(owner,0);}catch{process.exit(2);}},2000).unref();
  const state=await make(path.resolve(process.argv[2]));process.exit(state.ok?0:1);
}
