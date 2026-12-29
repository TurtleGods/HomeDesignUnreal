// make.mjs with recorded answers instead of the AI, for the application's own check: nothing is sent and nothing is
// spent. Started by the application when it runs with -HomeformMakeSmoke -HomeformMakeScript=<this file>.
import fs from 'node:fs';
import path from 'node:path';
import {make} from './make.mjs';

const run=path.resolve(process.argv[2]),{from}=JSON.parse(fs.readFileSync(path.join(run,'request.json'),'utf8'));
// The first try has the wrong outline, which the checks must send back.
const table=(top,color='[.62,.42,.24]')=>`const m=material({name:'wood',texture:surface({kind:'wood',color:${color},second:[.35,.2,.1],scale:9}),roughness:.45}),dark=material({name:'steel',color:[.05,.05,.055],roughness:.4,metallic:.8});
supportAt({kind:'table',heights:[740]});
${top}
lathe({name:'foot',material:dark,profile:[[0,0],[260,0],[260,12],[60,30],[35,60],[35,700],[120,712],[0,712]],segments:64});`;
const square="box({name:'top',material:m,size:[900,30,900],center:[0,725,0]});",round="lathe({name:'top',material:m,profile:[[0,710],[440,710],[450,718],[450,734],[444,740],[0,740]],segments:96});";
const look=['view_model',{state:'closed',yaw:30,pitch:20,zoom:1,target:[0,0,0]}],plan=['plan',{items:['圓形桌面','中央桌腳','圓形底盤']}],done=summary=>['finish',{summary,checklist:[1,2,3].map(()=>({done:true,seen:'與照片一致'}))}];
const replies=from
  ?[[plan],[['write_model',{script:table(round,'[.16,.09,.05]')}],look],[done('桌面改成深胡桃木色，其他部分不變。')]]
  :[[plan],[['write_model',{script:table(square)}]],[['write_model',{script:table(round)}],look],[done('圓形木紋桌面，搭配黑色金屬中央桌腳與底盤。')]];
const state=await make(run,{key:'stand-in',fetcher:async(_,options)=>{
  if(JSON.parse(options.body).text?.format?.name==='visual_review'){
    const result={silhouette:29,proportions:19,materials:18,structure:15,details:9,function:5,fix:'',unknown:'底面'};
    return new Response(JSON.stringify({output:[{type:'message',content:[{type:'output_text',text:JSON.stringify(result)}]}],usage:{input_tokens:12000,output_tokens:500}}));
  }
  await new Promise(r=>setTimeout(r,1500));
  const calls=replies.shift();if(!calls)return new Response('{"error":{"message":"no more answers"}}',{status:400});
  return new Response(JSON.stringify({output:calls.map(([name,args],i)=>({type:'function_call',id:'f'+i,call_id:'c'+i,name,arguments:JSON.stringify(args)})),usage:{input_tokens:9000,output_tokens:1200}}),{status:200});
}});
process.exit(state.ok?0:1);
