// Selected reference-living assets. Metres, Y up, front +Z; no external dependencies.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {png,encodeGlb} from './furniture_assets.mjs';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../../SourceAssets/model-packs');
const flag=process.argv.indexOf('--pack');
const pack=flag<0?path.join(root,'lounge'):path.resolve(process.argv[flag+1]);
const check=process.argv.includes('--check');
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=v=>{const l=Math.hypot(...v);return v.map(x=>x/(l||1));};
let meshes=[];
function mesh(name,material){const m={name,material,pos:[],norm:[],uv:[],ind:[]};meshes.push(m);return m;}
function tri(m,a,b,c){m.ind.push(a,b,c);}
// A rounded box has flat faces and rounded edges, with true outward normals.
function box(name,size,center,material=0,r=.002,n=6){
  const m=mesh(name,material),half=size.map(x=>x/2),inner=half.map(x=>Math.max(0,x-r));
  for(let axis=0;axis<3;axis++)for(const sign of [-1,1]){
    const u=(axis+1)%3,v=(axis+2)%3,first=m.pos.length;
    for(let j=0;j<=n;j++)for(let i=0;i<=n;i++){
      const p=[0,0,0];p[axis]=sign*half[axis];p[u]=(i/n*2-1)*half[u];p[v]=(j/n*2-1)*half[v];
      const q=p.map((x,k)=>Math.max(-inner[k],Math.min(inner[k],x))),normal=unit(sub(p,q));
      m.pos.push(q.map((x,k)=>center[k]+x+normal[k]*r));m.norm.push(normal);
      m.uv.push([p[u]/Math.max(size[u],.001)+.5,p[v]/Math.max(size[v],.001)+.5]);
      if(i<n&&j<n){const a=first+j*(n+1)+i,b=a+1,c=a+n+1,d=c+1;
        if(sign>0)m.ind.push(a,b,d,a,d,c);else m.ind.push(a,d,b,a,c,d);}
    }
  }
  return m;
}
function tube(name,a,b,r0,r1,material=0,n=10){
  const m=mesh(name,material),t=unit(sub(b,a)),u=unit(cross(t,Math.abs(t[1])>.95?[1,0,0]:[0,1,0])),v=cross(t,u);
  for(let j=0;j<2;j++)for(let i=0;i<=n;i++){
    const angle=i/n*2*Math.PI,nor=u.map((x,k)=>x*Math.cos(angle)+v[k]*Math.sin(angle));
    m.pos.push((j?b:a).map((x,k)=>x+nor[k]*(j?r1:r0)));m.norm.push(nor);m.uv.push([i/n,j]);
    if(j===0&&i<n){const x=i,y=i+n+1;m.ind.push(x,x+1,y+1,x,y+1,y);}
  }
  for(const [p,sign,start] of [[a,-1,0],[b,1,n+1]]){
    const c=m.pos.length;m.pos.push(p);m.norm.push(t.map(x=>x*sign));m.uv.push([.5,.5]);
    for(let i=0;i<n;i++)sign>0?tri(m,c,start+i,start+i+1):tri(m,c,start+i+1,start+i);
  }
}
function pot(){
  const m=mesh('Hollow tapered concrete planter',2),profile=[[.12,0],[.15,.015],[.16,.38],[.155,.40],[.14,.40],[.14,.36]],n=48;
  for(let j=0;j<profile.length;j++)for(let i=0;i<=n;i++){
    const a=i/n*2*Math.PI,[r,y]=profile[j],prev=profile[Math.max(0,j-1)],next=profile[Math.min(profile.length-1,j+1)];
    const normal=unit([next[1]-prev[1],prev[0]-next[0]]);
    m.pos.push([r*Math.cos(a),y,r*Math.sin(a)]);m.norm.push([normal[0]*Math.cos(a),normal[1],normal[0]*Math.sin(a)]);m.uv.push([i/n,y/.4]);
    if(j<profile.length-1&&i<n){const x=j*(n+1)+i,k=x+n+1;m.ind.push(x,k,x+1,x+1,k,k+1);}
  }
  // Soil hides the open pot interior without filling the rim.
  tube('Visible dark soil',[0,.355,0],[0,.36,0],.14,.14,3,48);
}
function leaf(name,base,tip,width,material){
  const m=mesh(name,material),axis=unit(sub(tip,base)),side=unit(cross(axis,[0,0,1]));
  const face=unit(cross(side,axis));
  for(let j=0;j<=6;j++)for(let k=0;k<3;k++){
    const t=j/6,s=k-1,w=Math.sin(Math.PI*t)*width;
    m.pos.push(base.map((x,i)=>x+(tip[i]-x)*t+side[i]*s*w+face[i]*Math.sin(Math.PI*t)*(.012-.006*Math.abs(s))));
    m.norm.push(face);m.uv.push([k/2,t]);
  }
  // Single vertex at each end avoids collapsed triangles at leaf tips.
  for(let j=0;j<6;j++)for(let k=0;k<2;k++){
    const a=j*3+k,b=a+3;
    if(j>0)tri(m,a,b,a+1);
    if(j<5)tri(m,a+1,b,b+1);
  }
}
function pillow(color){
  const m=mesh('Soft cushion with gathered corners',0),n=30;
  // Two domed panels joined by a narrow stitched edge.
  for(const sign of [-1,1]){
    const first=m.pos.length;
    const surface=(u,v)=>{
      const dome=Math.pow(Math.max(0,(1-u*u)*(1-v*v)),.65);
      const wrinkle=.0017*Math.sin(38*u+4*v)*Math.pow(Math.abs(v),9)*(1-u*u);
      return [.225*u,.225+.225*v,sign*(.008+.067*dome+wrinkle)];
    };
    for(let j=0;j<=n;j++)for(let i=0;i<=n;i++){
      const u=i/n*2-1,v=j/n*2-1,p=surface(u,v),e=.0001;
      const du=sub(surface(Math.min(1,u+e),v),surface(Math.max(-1,u-e),v));
      const dv=sub(surface(u,Math.min(1,v+e)),surface(u,Math.max(-1,v-e)));
      m.pos.push(p);m.norm.push(unit(cross(du,dv)).map(x=>x*sign));m.uv.push([i/n,j/n]);
      if(i<n&&j<n){const a=first+j*(n+1)+i,b=a+1,c=a+n+1,d=c+1;
        if(sign>0)m.ind.push(a,b,d,a,d,c);else m.ind.push(a,d,b,a,c,d);}
    }
  }
  for(let side=0;side<4;side++){
    const coords=t=>side===0?[-.225+.45*t,0,0]:side===1?[.225,.45*t,0]:side===2?[.225-.45*t,.45,0]:[-.225,.45-.45*t,0];
    for(let i=0;i<30;i++)tube('Piped seam '+side+' '+i,coords(i/30),coords((i+1)/30),.002,.002,0,6);
  }
  // Close panel edges with matching fabric strips.
  box('Edge band',[.45,.45,.016],[0,.225,0],0,.001,2);
}
function texture(kind){
  const n=512,rgb=Buffer.alloc(n*n*3),normal=Buffer.alloc(n*n*3);
  for(let y=0;y<n;y++)for(let x=0;x<n;x++){
    const k=(y*n+x)*3;
    const grain=Math.sin(y*.41+Math.sin(x*.022)*1.8)+.35*Math.sin(y*1.73+x*.003);
    const weave=Math.sin(x*Math.PI/2)*Math.sin(y*Math.PI/2);
    const noise=((x*37+y*67+x*y*13)%101)/100-.5;
    const base=kind==='wood'?[183,143,96]:[235,231,220],v=kind==='wood'?grain*7+noise*4:weave*10+noise*3;
    for(let c=0;c<3;c++)rgb[k+c]=Math.max(0,Math.min(255,base[c]+v));
    normal[k]=128+(kind==='wood'?0:Math.cos(x*Math.PI/2)*9);normal[k+1]=128+(kind==='wood'?Math.cos(y*.41)*4:Math.cos(y*Math.PI/2)*9);normal[k+2]=254;
  }
  return [png(n,n,rgb),png(n,n,normal)];
}
const plain=(name,color,roughness=.7,metallic=0)=>({name,pbrMetallicRoughness:{baseColorFactor:[...color,1],roughnessFactor:roughness,metallicFactor:metallic}});
const wood={name:'Pale oak with directional grain',pbrMetallicRoughness:{baseColorTexture:{index:0},roughnessFactor:.48,metallicFactor:0},normalTexture:{index:1,scale:.25}};
const entries=[];
function save(file,bytes,output=pack){const dest=path.join(output,file);if(check){if(!fs.readFileSync(dest).equals(bytes))throw Error('Outdated '+dest);}else{fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,bytes);}}
function finish(id,name,dimensions,properties,materials,kind='fabric'){
  // Match nominal envelope once; never rely on importer scaling for proportions.
  const lo=[Infinity,Infinity,Infinity],hi=[-Infinity,-Infinity,-Infinity];
  for(const m of meshes)for(const p of m.pos)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],p[k]);hi[k]=Math.max(hi[k],p[k]);}
  const scale=dimensions.map((x,k)=>x/(hi[k]-lo[k]));
  for(const m of meshes){
    m.pos=m.pos.map(p=>p.map((x,k)=>(x-(k===1?lo[k]:(hi[k]+lo[k])/2))*scale[k]));
    m.norm=m.norm.map(p=>unit(p.map((x,k)=>x/scale[k])));
    for(let i=0;i<m.ind.length;i+=3){const [a,b,c]=m.ind.slice(i,i+3).map(j=>m.pos[j]);if(Math.hypot(...cross(sub(b,a),sub(c,a)))<1e-12)throw Error('Degenerate '+m.name);}
    if(m.pos.flat().some(x=>!Number.isFinite(x)))throw Error('Nonfinite '+id);
  }
  const def={id,name,dimensions_m:dimensions,properties:{can_sit:false,...properties},accuracy:'visual approximation',reference:'User-selected reference living room; proposed real-world dimensions, not image measurements',construction:{version:1,front:'+Z',origin:'bottom center'}};
  const bytes=encodeGlb(def,meshes,materials,texture(kind)),file=`models/${id}.glb`;
  const output=flag<0 && id==='reference-wall-tv-65' ? path.join(root,'appliances') : pack;
  save(file,bytes,output);save(`source/${id}.json`,Buffer.from(JSON.stringify(def,null,2)+'\n'),output);
  if(output===pack)entries.push({id,name,file,dimensions_m:dimensions,sha256:createHash('sha256').update(bytes).digest('hex'),properties:def.properties,accuracy:def.accuracy});
  console.log(`${check?'Verified':'Built'} ${id}: ${meshes.reduce((s,m)=>s+m.ind.length/3,0)} triangles`);meshes=[];
}
box('Bevelled oak tabletop',[1.10,.045,.55],[0,.3575,0],0,.006,12);
box('Recessed oak plinth',[.69,.32,.38],[0,.175,0],0,.004,8);
box('Dark recessed foot',[.62,.015,.32],[0,.0075,0],1,.002,4);
finish('reference-coffee-table-oak-110','F02 淺橡木茶几 110 cm',[1.1,.38,.55],{type:'table',support_surface_height_m:.38},[wood,plain('Recessed foot',[.055,.038,.022])],'wood');
box('Cabinet carcass',[.8,.3,.36],[0,.15,-.01],0,.002,8);
for(const x of [-.2,.2])box('Handleless door '+x,[.396,.292,.018],[x,.149,.181],0,.0015,8);
box('Top finger pull shadow',[.784,.006,.007],[0,.294,.177],1,.001,2);
finish('reference-floating-cabinet-white-80','F03 暖白懸浮電視櫃模組 80 cm',[.8,.3,.38],{type:'cabinet',default_elevation_m:.2,support_surface_height_m:.3},[plain('Warm white satin lacquer',[.82,.79,.72],.45),plain('Door reveal',[.045,.04,.035])]);
box('Slim black TV frame',[1.45,.84,.029],[0,.42,.0105],0,.004,10);
box('Glass screen',[1.43,.811,.003],[0,.424,.0265],1,.001,6);
box('Rear electronics',[.78,.46,.019],[0,.38,-.0135],0,.003,6);
box('Wall bracket',[.42,.25,.004],[0,.40,-.023],2,.001,4);
box('Standby indicator',[.004,.002,.001],[.55,.010,.028],3,.0003,2);
finish('reference-wall-tv-65','F04 黑色細框壁掛電視 65 吋',[1.45,.84,.05],{type:'object',default_elevation_m:.8},[plain('Black bezel',[.009,.011,.012],.35),plain('Screen off glass',[.012,.017,.022],.12),plain('Wall bracket',[.025,.027,.028],.4,.7),plain('Standby indicator',[.2,.025,.018])]);
pot();tube('Main trunk',[0,.36,0],[.015,1.46,.01],.017,.003,0,12);
for(let j=0;j<22;j++){
  const angle=j*2.39996323,height=.55+j*.036,reach=.17+.09*Math.sin(j*1.7)**2;
  const a=[.01,height,0],b=[Math.cos(angle)*reach,height+.16,Math.sin(angle)*reach];
  tube('Branch '+j,a,b,.004,.0012,0,8);
  for(let k=0;k<9;k++){
    const t=.25+k*.085,p=a.map((x,i)=>x+(b[i]-x)*t),s=k%2?1:-1;
    const d=angle+s*.85,tip=[p[0]+Math.cos(d)*.085,p[1]+.035,p[2]+Math.sin(d)*.085];
    leaf('Leaf '+j+' '+k,p,tip,.019,1+j%2*3);
  }
}
finish('reference-indoor-tree-150','D03 小葉高植栽與水泥盆 150 cm',[.6,1.5,.6],{type:'object'},[plain('Bark',[.12,.075,.032]),{...plain('Olive leaves',[.065,.13,.026],.62),doubleSided:true},plain('Warm concrete',[.68,.64,.56],.9),plain('Soil',[.055,.033,.016]),{...plain('Young leaves',[.13,.21,.045],.65),doubleSided:true}]);
for(const [suffix,label,tint] of [['forest','深綠',[.035,.065,.027]],['olive','橄欖綠',[.15,.17,.065]],['ivory','米色',[.7,.59,.43]]]){
  pillow();
  finish('reference-cushion-'+suffix+'-45',`D01 ${label}布抱枕 45 cm`,[.45,.45,.15],{type:'object',rests_on_surfaces:true},[{name:label+' woven fabric',pbrMetallicRoughness:{baseColorFactor:[...tint,1],baseColorTexture:{index:0},metallicFactor:0,roughnessFactor:.95},normalTexture:{index:1,scale:.4}}]);
}
save('reference-living-entries.json',Buffer.from(JSON.stringify(entries,null,2)+'\n'));
