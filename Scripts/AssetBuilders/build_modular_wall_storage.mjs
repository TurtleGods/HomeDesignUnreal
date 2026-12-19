// Reference wall storage: metres, Y up, front +Z. No external dependencies.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {encodeGlb,zip} from './furniture_assets.mjs';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..');
const pack=path.join(root,'SourceAssets/model-packs/lounge');
const check=process.argv.includes('--check');
const materials=[
  ['White powder coated steel',[.86,.86,.83],.42,.12],
  ['White cabinet and drawer fronts',[.9,.89,.86],.48,0],
  ['Brushed steel mounting rails',[.48,.5,.51],.28,.85],
  ['Recessed pull interior',[.018,.019,.02],.8,0],
].map(([name,color,roughnessFactor,metallicFactor])=>({name,pbrMetallicRoughness:{baseColorFactor:[...color,1],roughnessFactor,metallicFactor}}));
let meshes=[];
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=v=>{const l=Math.hypot(...v);return v.map(x=>x/(l||1));};
function box(name,size,center,material=0,r=.0005,n=4){
  r=Math.min(r,...size.map(x=>x/3));
  const m={name,material,pos:[],norm:[],uv:[],ind:[]};meshes.push(m);
  const half=size.map(x=>x/2),inner=half.map(x=>x-r);
  for(let axis=0;axis<3;axis++)for(const sign of [-1,1]){
    const u=(axis+1)%3,v=(axis+2)%3,first=m.pos.length;
    for(let j=0;j<=n;j++)for(let i=0;i<=n;i++){
      const p=[0,0,0];p[axis]=sign*half[axis];p[u]=(i/n*2-1)*half[u];p[v]=(j/n*2-1)*half[v];
      const q=p.map((x,k)=>Math.max(-inner[k],Math.min(inner[k],x))),normal=unit(sub(p,q));
      m.pos.push(q.map((x,k)=>center[k]+x+normal[k]*r));m.norm.push(normal);m.uv.push([i/n,j/n]);
      if(i<n&&j<n){const a=first+j*(n+1)+i,b=a+1,c=a+n+1,d=c+1;
        if(sign>0)m.ind.push(a,b,d,a,d,c);else m.ind.push(a,d,b,a,c,d);}
    }
  }
}
function frame(z=0){
  for(const x of [-.59,0,.59]){
    // Open slots are actual gaps between side strips and bridges.
    for(const dx of [-.0065,.0065])box('Rail side strip',[.007,1.2,.003],[x+dx,.6,z+.0075],2);
    box('Rail wall web',[.02,1.2,.003],[x,.6,z-.0075],2);
    for(let i=0;i<48;i++)box('Rail slot bridge',[.006,.01,.015],[x,.005+i*.025,z],2);
    for(const y of [.045,.6,1.155]){
      box('Mounting screw head',[.006,.006,.002],[x,y,z+.009],2);
      box('Screw driver recess',[.004,.0009,.0003],[x,y,z+.01015],3,.0001,2);
    }
  }
}
function shelf(x=0,y=0,z=0){
  box('Folded steel shelf',[.57,.012,.282],[x,y+.006,z],0);
  for(const dx of [-.284,.284]){
    box('Shelf side upstand',[.002,.068,.282],[x+dx,y+.046,z],0);
    box('Shelf support bracket',[.003,.025,.26],[x+dx,y-.0125,z-.006],0);
  }
}
function cabinet(count,x=0,y=0){
  box('Cabinet top',[.6,.012,.3],[x,y+.294,0],1);
  box('Cabinet bottom',[.6,.012,.3],[x,y+.006,0],1);
  for(const dx of [-.294,.294])box('Cabinet side',[.012,.276,.3],[x+dx,y+.15,0],1);
  box('Cabinet back',[.576,.276,.01],[x,y+.15,-.145],1);
  for(let i=0;i<count;i++){
    const low=y+.014+i*.272/count,high=y+.014+(i+1)*.272/count-.003;
    // A U-shaped front leaves a real finger notch, backed by a dark inset.
    box('Drawer front lower',[.57,high-low-.014,.012],[x,(low+high-.014)/2,.144],1);
    for(const dx of [-.1625,.1625])box('Drawer front notch shoulder',[.245,.014,.012],[x+dx,high-.007,.144],1);
    box('Recessed finger pull',[.083,.017,.004],[x,high-.006,.134],3,.002);
    box('Drawer interior base',[.546,.008,.253],[x,low+.006,-.0015],1);
  }
}
const placements=[
  {id:'wall-storage-steel-frame-120',position_m:[0,0,-.141]},
  {id:'wall-storage-drawer-double-60',position_m:[-.3,0,0]},
  {id:'wall-storage-drawer-single-60',position_m:[.3,0,0]},
  ...[-.295,.295].flatMap(x=>(x<0?[.46,.76,1.06]:[.46,1.06]).map(y=>({id:'wall-storage-shelf-57',position_m:[x,y-.025,.009]}))),
];
const entries=[];
function write(file,bytes){
  const dest=path.join(pack,file);
  if(check){if(!fs.readFileSync(dest).equals(bytes))throw Error('Outdated '+file);}
  else{fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,bytes);}
}
function finish(id,name,dimensions,construction={}){
  // Ground each standalone module, recording exactly how to compose it.
  const lo=[0,1,2].map(k=>Math.min(...meshes.flatMap(m=>m.pos.map(p=>p[k]))));
  const hi=[0,1,2].map(k=>Math.max(...meshes.flatMap(m=>m.pos.map(p=>p[k]))));
  const origin=[(lo[0]+hi[0])/2,lo[1],(lo[2]+hi[2])/2];
  for(let k=0;k<3;k++)if(Math.abs(hi[k]-lo[k]-dimensions[k])>1e-8)throw Error('Envelope '+id+' '+k);
  for(const m of meshes){
    m.pos=m.pos.map(p=>sub(p,origin));
    for(let i=0;i<m.ind.length;i+=3){const [a,b,c]=m.ind.slice(i,i+3).map(j=>m.pos[j]);
      const normal=cross(sub(b,a),sub(c,a));
      if(Math.hypot(...normal)<1e-13)throw Error('Degenerate '+m.name);
      if(normal.reduce((s,v,k)=>s+v*m.norm[m.ind[i]][k],0)<=0)throw Error('Inverted '+m.name);
    }
  }
  const def={id,name,dimensions_m:dimensions,properties:{type:id.includes('shelf')||id.includes('frame')?'shelf':'storage',can_sit:false},accuracy:'visual approximation',reference:construction.reference||'User wall shelving photograph; overall 120 x 30 x 120 cm specified by user; module sizes estimated',construction:{front:'+Z',origin:'bottom center',static_drawers:id.includes('drawer')||id.includes('complete'),...construction}};
  const bytes=encodeGlb(def,meshes,materials,[]),file=`models/${id}.glb`;
  write(file,bytes);write(`source/${id}.json`,Buffer.from(JSON.stringify(def,null,2)+'\n'));
  entries.push({id,name,file,dimensions_m:dimensions,sha256:createHash('sha256').update(bytes).digest('hex'),properties:def.properties,accuracy:def.accuracy});
  console.log(`${check?'Verified':'Built'} ${id}: ${meshes.reduce((s,m)=>s+m.ind.length/3,0)} triangles`);meshes=[];
}
frame();finish('wall-storage-steel-frame-120','壁掛收納｜三軌鋼架 120 × 120 cm',[1.2,1.2,.0193]);
shelf();finish('wall-storage-shelf-57','壁掛收納｜白色層板 57 × 28.2 cm',[.571,.105,.282]);
cabinet(1);finish('wall-storage-drawer-single-60','壁掛收納｜單層抽屜櫃 60 cm',[.6,.3,.3]);
cabinet(2);finish('wall-storage-drawer-double-60','壁掛收納｜雙層抽屜櫃 60 cm',[.6,.3,.3]);
frame(-.14035);cabinet(2,-.3);cabinet(1,.3);
for(const x of [-.295,.295])for(const y of (x<0?[.46,.76,1.06]:[.46,1.06]))shelf(x,y,.009);
finish('wall-storage-complete-120','壁掛收納｜完整組合 120 × 30 × 120 cm',[1.2,1.2,.3],{assembly:placements,assembly_note:'Module placement uses bottom-center origins. Shelf supports extend 2.5 cm below the board. Wall is -Z. Set desired wall elevation for the entire composition.'});
// Separate reference: a 120 cm folded sheet-metal shelf, with two triangular
// wall brackets. The requested 3 cm height describes the board, not brackets.
box('Metal shelf top skin',[1.2,.002,.3],[0,.029,0],0,.0004);
for(const z of [-.149,.149])box('Folded long edge',[1.2,.028,.002],[0,.014,z],0,.0004);
for(const x of [-.599,.599])box('Folded end return',[.002,.028,.296],[x,.014,0],0,.0004);
function strut(name,a,b,width){
  const delta=sub(b,a),length=Math.hypot(...delta),direction=unit(delta);
  const u=[1,0,0],v=cross(u,direction);
  box(name,[width,length,width],a.map((x,k)=>(x+b[k])/2),0,.0007);
  const m=meshes.at(-1),center=a.map((x,k)=>(x+b[k])/2);
  const rotate=p=>p.map((_,k)=>u[k]*p[0]+direction[k]*p[1]+v[k]*p[2]);
  m.pos=m.pos.map(p=>rotate(sub(p,center)).map((x,k)=>x+center[k]));
  m.norm=m.norm.map(rotate);
}
for(const x of [-.54,.54]){
  box('Bracket wall mounting strip',[.016,.34,.004],[x,.15,-.146],0,.001);
  box('Bracket under shelf arm',[.014,.008,.292],[x,-.004,0],0,.001);
  strut('Diagonal triangular support',[x,.01,.137],[x,.296,-.142],.006);
  for(const y of [-.009,.307]){
    box('Wall fixing screw',[.007,.007,.002],[x,y,-.1425],2,.001);
    box('Screw driver slot',[.004,.001,.0004],[x,y,-.1413],3,.0001,2);
  }
  box('Shelf underside fixing',[.006,.002,.006],[x,-.009,.08],2,.0005);
}
finish('metal-wall-shelf-bracket-120','金屬層板含三角支架｜板體 120 × 30 × 3 cm',[1.2,.34,.3],{
  board_dimensions_m:[1.2,.03,.3],board_bottom_from_origin_m:.02,
  bracket_count:2,bracket_height_m:.34,material_source:'Existing lounge white powder coated steel and brushed mounting steel palette',
  reference:'User supplied metal shelf and triangular bracket photographs; board dimensions specified, bracket dimensions estimated',
});
// Floor cabinet, full overlay fronts above a recessed plinth.
box('Top',[.8,.017,.47],[0,.7515,0],1);
box('Plinth',[.792,.049,.453],[0,.0245,-.006],1);
box('Back',[.764,.694,.012],[0,.396,-.229],1);
for(const x of [-.391,.391])box('Side',[.018,.694,.45],[x,.396,-.01],1);
for(let i=0;i<3;i++){
  const y=.052+i*.231;
  box('Drawer shadow',[.764,.231,.006],[0,y+.112,.212],3);
  // Extruded polygon with sloped shoulders around the recessed pull.
  const m={name:'Notched drawer front',material:1,pos:[],norm:[],uv:[],ind:[]};
  meshes.push(m);
  const profile=[[-.398,0],[.398,0],[.398,.227],[.06,.227],[.055,.201],[-.055,.201],[-.06,.227],[-.398,.227]];
  const point=(i,z)=>[profile[i][0],y+profile[i][1],z];
  function quad(a,b,c,d){
    const n=unit(cross(sub(b,a),sub(c,a))),k=m.pos.length;
    for(const p of [a,b,c,d]){m.pos.push(p);m.norm.push(n);m.uv.push([p[0]+.5,p[1]+p[2]]);}
    m.ind.push(k,k+1,k+2,k,k+2,k+3);
  }
  for(let j=0;j<8;j++){
    const k=(j+1)%8;
    quad(point(j,.217),point(k,.217),point(k,.235),point(j,.235));
  }
  for(const z of [.217,.235])for(const ids of [[0,1,4,5],[1,2,3,4],[0,5,6,7]]){
    const pts=ids.map(j=>point(j,z));quad(...(z===.235?pts:pts.reverse()));
  }
}
finish('white-three-drawer-80','白色落地三抽櫃 80 cm',[.8,.76,.47],{reference:'User photograph, 80 × 47 × 76 cm',drawers:3});
const catalogPath=path.join(pack,'catalog.json'),catalog=JSON.parse(fs.readFileSync(catalogPath,'utf8'));
// Preserve the current pack version when rebuilding this subset.
catalog.models=catalog.models.map(m=>entries.find(e=>e.id===m.id)||m).concat(entries.filter(e=>!catalog.models.some(m=>m.id===e.id)));
write('catalog.json',Buffer.from(JSON.stringify(catalog,null,2)+'\n'));
if(!check && catalog.version==='1.12.0'){
  const files=['catalog.json','README.md','RELEASE-NOTES.md',...catalog.models.map(m=>m.file),...fs.readdirSync(path.join(pack,'source')).map(f=>'source/'+f)];
  const bytes=zip(files.map(f=>[f,fs.readFileSync(path.join(pack,f))]));
  const out=path.join(root,'Saved/Release');fs.mkdirSync(out,{recursive:true});
  const name='homeform-lounge-1.12.0.zip';fs.writeFileSync(path.join(out,name),bytes);
  fs.writeFileSync(path.join(out,name+'.sha256'),createHash('sha256').update(bytes).digest('hex')+'  '+name+'\n');
  console.log('Installable pack: '+path.join(out,name));
}
