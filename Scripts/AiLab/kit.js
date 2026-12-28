// The modelling kit. Runs inside the restricted interpreter together with the
// script the AI wrote; it has no files, network or modules. Millimetres, Y up,
// floor at Y=0, front towards +Z, centred on X and Z.
(function(){
const PI=Math.PI, meshes=[], materials=[], textures=[];
let vertices=0, seed=1;
Math.random=()=>{seed=(seed*16807)%2147483647;return seed/2147483647;};
const fail=m=>{throw new Error(m);};
const num=(v,what)=>Number.isFinite(v)?v:fail(what+' must be a finite number');
const vec=(v,n,what)=>Array.isArray(v)&&v.length===n&&v.every(Number.isFinite)?v:fail(what+' must be '+n+' finite numbers');
const sub=(a,b)=>a.map((x,i)=>x-b[i]), add=(a,b)=>a.map((x,i)=>x+b[i]), mul=(a,s)=>a.map(x=>x*s);
const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=v=>{const l=Math.hypot(...v);return l?mul(v,1/l):v;};

class Part {
  constructor(name,material,pos,ind,rest=pos.map(p=>[...p])){
    if(!(material in materials))fail('part "'+name+'" uses an unknown material');
    vertices+=pos.length;
    if(vertices>400000||meshes.length>600)fail('the model is too detailed');
    this.name=String(name||'part').slice(0,60);this.material=material;this.pos=pos;this.ind=ind;
    // Where each point sits on the uncut, unbent material. Textures follow this, so grain stays with a part that is turned or bent.
    this.rest=rest;meshes.push(this);
  }
  move(f){this.pos=this.pos.map(p=>vec(f(p),3,'map result'));return this;}
  map(f){
    this.move(f);
    // A map that stretches the part a lot makes a new shape rather than bending the old one.
    let a=0,b=0;const far=(p,q)=>Math.hypot(p[0]-q[0],p[1]-q[1],p[2]-q[2]);
    for(let i=0;i<this.ind.length;i+=3){const [p,q]=[this.ind[i],this.ind[i+1]];a+=far(this.pos[p],this.pos[q]);b+=far(this.rest[p],this.rest[q]);}
    if(!(a>.8*b&&a<1.25*b))this.rest=this.pos.map(p=>[...p]);
    return this;
  }
  translate(d){vec(d,3,'translate');return this.move(p=>add(p,d));}
  scale(s){vec(s,3,'scale');const f=p=>p.map((x,i)=>x*s[i]);this.rest=this.rest.map(f);return this.move(f);}
  // Degrees about X, then Y, then Z, around a pivot.
  rotate(deg,pivot=[0,0,0]){
    vec(deg,3,'rotate');vec(pivot,3,'pivot');
    const [a,b,c]=deg.map(d=>d*PI/180);
    return this.move(p=>{
      let [x,y,z]=sub(p,pivot);
      [y,z]=[y*Math.cos(a)-z*Math.sin(a),y*Math.sin(a)+z*Math.cos(a)];
      [x,z]=[x*Math.cos(b)+z*Math.sin(b),z*Math.cos(b)-x*Math.sin(b)];
      [x,y]=[x*Math.cos(c)-y*Math.sin(c),x*Math.sin(c)+y*Math.cos(c)];
      return add([x,y,z],pivot);
    });
  }
  copy(){const c=new Part(this.name,this.material,this.pos.map(p=>[...p]),[...this.ind],this.rest.map(p=>[...p]));c.along=this.along;return c;}
  // The model axis that the texture's u direction, such as wood grain, follows.
  grain(axis){if(!'xyz'.includes(axis)||axis.length!==1)fail('grain must be x, y or z');this.along='xyz'.indexOf(axis);return this;}
  // A mirrored copy across the plane x=0, y=0 or z=0.
  mirror(axis='x'){
    const k='xyz'.indexOf(axis);if(k<0)fail('mirror axis must be x, y or z');
    const m=this.copy();for(const list of [m.pos,m.rest])list.forEach(p=>p[k]=-p[k]);
    for(let i=0;i<m.ind.length;i+=3)[m.ind[i+1],m.ind[i+2]]=[m.ind[i+2],m.ind[i+1]];
    return m;
  }
}

function material({name='material',color,roughness=.6,metallic=0,texture=null,opacity=1,glow=0}={}){
  if(texture!==null&&!(texture in textures))fail('material "'+name+'" uses an unknown texture');
  color??=texture===null?[.7,.7,.7]:[1,1,1];
  vec(color,3,'color');
  const c=v=>Math.max(0,Math.min(1,v));
  materials.push({name:String(name).slice(0,60),color:color.map(c),roughness:c(num(roughness,'roughness')),metallic:c(num(metallic,'metallic')),texture,opacity:Math.max(.05,c(num(opacity,'opacity'))),glow:Math.max(0,Math.min(20,num(glow,'glow')))});
  return materials.length-1;
}

// Repeating value noise: fu and fv are whole numbers of cells across the tile.
const grids=new Map();
function noise(u,v,fu=8,fv=fu,seed=1){
  fu=Math.max(1,Math.min(1024,Math.round(fu)));fv=Math.max(1,Math.min(1024,Math.round(fv)));
  const key=(Math.round(seed)*1025+fu)*1025+fv;let g=grids.get(key);
  if(!g){
    if(grids.size>64)grids.clear();
    g=new Float32Array(fu*fv);
    for(let q=0;q<fv;q++)for(let p=0;p<fu;p++){let n=Math.imul(p+1,374761393)^Math.imul(q+1,668265263)^Math.imul(seed+1,1274126177);n=Math.imul(n^(n>>>13),1274126177);g[q*fu+p]=((n^(n>>>16))>>>0)/4294967295;}
    grids.set(key,g);
  }
  u-=Math.floor(u);v-=Math.floor(v);
  const x=u*fu,y=v*fv,i=x|0,j=y|0,a=x-i,b=y-j,s=a*a*(3-2*a),t=b*b*(3-2*b),k=i+1===fu?0:i+1,J=j*fu,K=j+1===fv?0:J+fu;
  const l=g[J+i],m=g[K+i];
  return l+(g[J+k]-l)*s+(m+(g[K+k]-m)*s-l-(g[J+k]-l)*s)*t;
}
function fbm(u,v,fu=4,fv=fu,octaves=4,seed=1){let s=0,a=.5,w=0;for(let k=0;k<Math.min(8,octaves);k++){s+=a*noise(u,v,fu*2**k,fv*2**k,seed+k);w+=a;a/=2;}return s/w;}
// A ready-made surface, computed outside the interpreter.
function surface({name,kind,color=[.5,.5,.5],second,scale,relief,variation}={}){
  if(!SurfaceKinds.includes(kind))fail('surface kind must be one of '+SurfaceKinds.join(', '));
  vec(color,3,'surface color');second??=color.map(c=>c*.6);vec(second,3,'surface second color');
  if(textures.length>=6)fail('at most 6 textures');
  const c=v=>Math.max(0,Math.min(1,v)),numbers={};
  for(const [k,v] of Object.entries({scale,relief,variation}))if(v!==undefined){if(num(v,'surface '+k)<0)fail('surface '+k+' is negative');numbers[k]=k==='variation'?c(v):k==='relief'?Math.min(5,v):v;}
  textures.push({name:String(name??kind).slice(0,60),preset:{kind,color:color.map(c),second:second.map(c),...numbers}});return textures.length-1;
}
// One of the user's own materials, loaded outside the interpreter.
function library({id,color,scale=1}={}){
  if(!LibraryIds.includes(id))fail('there is no library material "'+id+'"');
  if(color!==undefined){vec(color,3,"library color");color=color.map(c=>Math.max(0,Math.min(1,c)));}
  if(!(num(scale,'library scale')>=.25&&scale<=4))fail('library scale must be 0.25 to 4');
  if(textures.length>=6)fail('at most 6 textures');
  textures.push({name:id,library:{id,color,scale}});return textures.length-1;
}
// A square repeating surface, sampled once per pixel.
function texture({name='texture',size,pixels=512,pixel}){
  if(!(num(size,'texture size')>=5&&size<=4000))fail('texture size must be 5 to 4000 mm');
  if(typeof pixel!=='function')fail('texture needs a pixel function');
  if(textures.length>=6)fail('at most 6 textures');
  const n=pixels>=1024?1024:pixels>=512?512:256,rows=[],byte=v=>Math.max(0,Math.min(255,Math.round(v)));
  const table=Array.from({length:4097},(_,i)=>{const v=i/4096;return Math.round(255*(v<=.0031308?12.92*v:1.055*v**(1/2.4)-.055));}),srgb=v=>table[v<=0?0:v>=1?4096:v*4096+.5|0];
  for(let y=0;y<n;y++){
    let row='';
    for(let x=0;x<n;x++){
      const p=pixel((x+.5)/n,(y+.5)/n),k=p?.color,h=p?.height??0,r=p?.roughness??.7;
      if(!Array.isArray(k)||!Number.isFinite(k[0]+k[1]+k[2]+h+r))fail('texture "'+name+'" must return a finite {color,height,roughness} for every pixel');
      const e=Math.max(0,Math.min(65535,Math.round(h*2000)+32768));
      row+=String.fromCharCode(srgb(k[0]),srgb(k[1]),srgb(k[2]),byte(255*r),e>>8,e&255);
    }
    rows.push(row);
  }
  textures.push({name:String(name).slice(0,60),size,pixels:n,data:rows.join('')});return textures.length-1;
}

function rounded(size,r,flat){
  const half=size.map(x=>x/2);r=Math.max(0,Math.min(r,...half.map(h=>h*.999)));
  const inner=half.map(h=>h-r),pos=[],ind=[],arc=r>12?6:r>0?3:0;
  const line=k=>{
    const out=[];
    for(let i=arc;i>0;i--)out.push(-inner[k]-r*Math.tan(i/arc*PI/4));
    for(let i=0;i<=flat;i++)out.push(-inner[k]+2*inner[k]*i/flat);
    for(let i=1;i<=arc;i++)out.push(inner[k]+r*Math.tan(i/arc*PI/4));
    return out;
  };
  for(let axis=0;axis<3;axis++)for(const s of [-1,1]){
    const u=(axis+1)%3,v=(axis+2)%3,U=line(u),V=line(v),first=pos.length,w=U.length;
    V.forEach((b,j)=>U.forEach((a,i)=>{
      const p=[0,0,0];p[axis]=s*half[axis];p[u]=a;p[v]=b;
      const q=p.map((x,k)=>Math.max(-inner[k],Math.min(inner[k],x)));
      pos.push(r?add(q,mul(unit(sub(p,q)),r)):p);
      if(i<w-1&&j<V.length-1){const A=first+j*w+i,B=A+1,C=A+w,D=C+1;ind.push(...(s>0?[A,B,D,A,D,C]:[A,D,B,A,C,D]));}
    }));
  }
  return [pos,ind];
}
function box({name='box',material=0,size,center=[0,0,0],radius=1}){
  vec(size,3,'box size');vec(center,3,'box center');if(Math.min(...size)<=0)fail('box size must be positive');
  const [p,i]=rounded(size,num(radius,'radius'),1);
  return new Part(name,material,p.map(x=>add(x,center)),i);
}
// A padded form: a generously rounded box whose top (and optionally front) swells.
function cushion({name='cushion',material=0,size,center=[0,0,0],radius=40,crown=20,front=0}){
  vec(size,3,'cushion size');vec(center,3,'cushion center');if(Math.min(...size)<=0)fail('cushion size must be positive');
  const [p,i]=rounded(size,num(radius,'radius'),10),h=size.map(x=>x/2),k=x=>Math.max(0,1-x*x);
  const q=p.map(([x,y,z])=>[x,y+(y>0?crown*k(x/h[0])*k(z/h[2])*y/h[1]:0),z+(z>0?front*k(x/h[0])*k(y/h[1])*z/h[2]:0)]);
  for(const a of [1,2]){
    const lo=Math.min(...q.map(v=>v[a])),hi=Math.max(...q.map(v=>v[a]));
    q.forEach(v=>v[a]=-h[a]+size[a]*(v[a]-lo)/(hi-lo));
  }
  return new Part(name,material,q.map(x=>add(x,center)),i);
}
// A sewn, stuffed form: two domed panels, a side band between two seams, and piping along both seams.
// axis is the direction of its thickness: 'y' for a seat cushion, 'z' for a back cushion, 'x' for an arm.
function upholstered({name='upholstered',material=0,size,center=[0,0,0],axis='y',corner=35,crown=20,bulge=6,piping=4,wrinkle=0}){
  vec(size,3,'upholstered size');vec(center,3,'upholstered center');if(Math.min(...size)<=0)fail('upholstered size must be positive');
  const t='xyz'.indexOf(axis);if(t<0)fail('upholstered axis must be x, y or z');
  const u=(t+1)%3,v=(t+2)%3;num(corner,'corner');
  piping=Math.max(0,Math.min(num(piping,'piping'),size[t]*.1));crown=Math.max(0,Math.min(num(crown,'crown'),size[t]*.45));bulge=Math.max(0,Math.min(num(bulge,'bulge'),size[u]*.1,size[v]*.1));
  const out=Math.max(bulge,piping),W=size[u]-2*out,H=size[v]-2*out,seam=size[t]/2-Math.max(crown,piping);
  if(!(W>0&&H>0))fail('upholstered size is too small for its piping');
  // The outline is evenly divided so the panels bend smoothly.
  const raw=roundedRect(W,H,corner,8),loop=[];
  raw.forEach((p,i)=>{const q=raw[(i+1)%raw.length],n=Math.max(1,Math.ceil(Math.hypot(q[0]-p[0],q[1]-p[1])/45));for(let k=0;k<n;k++)loop.push([p[0]+(q[0]-p[0])*k/n,p[1]+(q[1]-p[1])*k/n]);});
  const M=loop.length,pos=[],ind=[],normal=loop.map((p,i)=>{const a=loop[(i+M-1)%M],b=loop[(i+1)%M];return unit([b[1]-a[1],a[0]-b[0]]);});
  const put=(a,b,c)=>{const p=[0,0,0];p[u]=a;p[v]=b;p[t]=c;pos.push(p);};
  const S=[1,.985,.95,.9,.82,.7,.55,.38,.2],B=8;
  // Slack cloth: broad, shallow folds that die out at the seams and differ from part to part.
  num(wrinkle,'wrinkle');const own=meshes.length+3,fold=(a,b,s)=>wrinkle?2*Math.min(wrinkle,crown+2)*(fbm(a/1200+.5,b/1200+.5,7,7,2,own)-.5)*(1-s**4):0;
  const dome=(a,b,s)=>crown*Math.sqrt(Math.max(0,(1-(2*a/W)**2)*(1-(2*b/H)**2)))*(1-s**8)+fold(a,b,s);
  // Rings run from the lower centre, round the band, to the upper centre.
  put(0,0,-seam-dome(0,0,0));
  for(const s of [...S].reverse())for(const [a,b] of loop)put(a*s,b*s,-seam-dome(a*s,b*s,s));
  for(let j=1;j<B;j++)loop.forEach(([a,b],i)=>{const e=bulge*Math.sin(PI*j/B);put(a+normal[i][0]*e,b+normal[i][1]*e,-seam+2*seam*j/B);});
  for(const s of S)for(const [a,b] of loop)put(a*s,b*s,seam+dome(a*s,b*s,s));
  put(0,0,seam+dome(0,0,0));
  const rings=S.length*2+B-1,last=pos.length-1;
  for(let i=0;i<M;i++){
    const k=(i+1)%M;ind.push(0,1+k,1+i,last,last-M+i,last-M+k);
    for(let j=0;j<rings-1;j++){const a=1+j*M+i,b=1+j*M+k;ind.push(a,b,b+M,a,b+M,a+M);}
  }
  if(piping>0)for(const side of [-1,1]){
    const first=pos.length,n=10;
    loop.forEach(([a,b],i)=>{for(let k=0;k<n;k++){const w=2*PI*k/n;put(a+normal[i][0]*piping*Math.cos(w),b+normal[i][1]*piping*Math.cos(w),side*seam+piping*Math.sin(w));}});
    for(let i=0;i<M;i++)for(let k=0;k<n;k++){const a=first+i*n+k,b=first+i*n+(k+1)%n,c=first+((i+1)%M)*n+k,d=first+((i+1)%M)*n+(k+1)%n;ind.push(a,c,d,a,d,b);}
  }
  for(let k=0;k<3;k++){let lo=1e9,hi=-1e9;for(const p of pos){lo=Math.min(lo,p[k]);hi=Math.max(hi,p[k]);}for(const p of pos)p[k]=center[k]-size[k]/2+size[k]*(p[k]-lo)/(hi-lo);}
  return new Part(name,material,pos,ind);
}
// A solid of revolution about Y. profile is [radius, y] from the bottom, round the outside, to the top.
function lathe({name='lathe',material=0,profile,center=[0,0,0],segments=64}){
  if(!Array.isArray(profile)||profile.length<2)fail('lathe profile needs two or more [radius, y] points');
  profile.forEach(p=>{vec(p,2,'profile point');if(p[0]<0)fail('a lathe radius is negative');});
  const n=Math.max(12,Math.min(128,Math.round(segments))),pos=[],ind=[];
  for(const [r,y] of profile)for(let i=0;i<n;i++)pos.push([r*Math.cos(2*PI*i/n)+center[0],y+center[1],r*Math.sin(2*PI*i/n)+center[2]]);
  for(let j=0;j<profile.length-1;j++)for(let i=0;i<n;i++){
    const a=j*n+i,b=j*n+(i+1)%n,c=a+n,d=b+n;ind.push(a,c,b,b,c,d);
  }
  for(const [j,flip] of [[0,0],[profile.length-1,1]])if(profile[j][0]>0&&!(profile[0][0]===profile.at(-1)[0]&&profile[0][1]===profile.at(-1)[1])){
    const c=pos.length;pos.push([center[0],profile[j][1]+center[1],center[2]]);
    for(let i=0;i<n;i++){const a=j*n+i,b=j*n+(i+1)%n;ind.push(...(flip?[c,b,a]:[c,a,b]));}
  }
  return new Part(name,material,pos,ind);
}
function area(o){return o.reduce((s,[x,y],i)=>{const [a,b]=o[(i+1)%o.length];return s+x*b-a*y;},0)/2;}
// idx lists the points of o in order; a hole joined by a bridge repeats two of them.
function triangulate(o,idx=o.map((_,i)=>i)){
  const same=(p,q)=>Math.abs(p[0]-q[0])<1e-9&&Math.abs(p[1]-q[1])<1e-9;
  const out=[],c=(a,b,p)=>(b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);
  let guard=idx.length*idx.length+10;
  while(idx.length>3&&guard-->0){
    let cut=false;
    for(let i=0;i<idx.length;i++){
      const [A,B,C]=[idx[(i+idx.length-1)%idx.length],idx[i],idx[(i+1)%idx.length]],a=o[A],b=o[B],d=o[C];
      if(c(a,b,d)<=1e-9)continue;
      if(idx.some(k=>!same(o[k],a)&&!same(o[k],b)&&!same(o[k],d)&&c(a,b,o[k])>=0&&c(b,d,o[k])>=0&&c(d,a,o[k])>=0))continue;
      out.push(A,B,C);idx.splice(i,1);cut=true;break;
    }
    if(!cut){const i=idx.findIndex((_,i)=>Math.abs(c(o[idx[(i+idx.length-1)%idx.length]],o[idx[i]],o[idx[(i+1)%idx.length]]))<=1e-9);if(i<0)fail('an extrude outline crosses itself');idx.splice(i,1);}
  }
  out.push(...idx);return out;
}
// Joins holes to the outline with invisible cuts, so that the face is one polygon.
function bridge(o,loops){
  const side=(a,b,p)=>(b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);
  const hits=(a,b,c,d)=>side(a,b,c)*side(a,b,d)<-1e-12&&side(c,d,a)*side(c,d,b)<-1e-12;
  let idx=[...loops[0]];const edges=loops.flatMap(l=>l.map((k,i)=>[k,l[(i+1)%l.length]]));
  for(const hole of loops.slice(1).sort((a,b)=>Math.max(...b.map(k=>o[k][0]))-Math.max(...a.map(k=>o[k][0])))){
    let best=null;
    hole.forEach((h,i)=>idx.forEach((k,j)=>{
      const d=Math.hypot(o[h][0]-o[k][0],o[h][1]-o[k][1]);if(best&&d>=best.d)return;
      if(edges.some(([a,b])=>a!==h&&b!==h&&a!==k&&b!==k&&hits(o[h],o[k],o[a],o[b])))return;
      // The cut must leave the outline through its inside.
      const p=o[idx[(j+idx.length-1)%idx.length]],n=o[idx[(j+1)%idx.length]],q=o[k],t=o[h],left=side(p,q,t)>0,right=side(q,n,t)>0;
      if(side(p,q,n)>=0?!(left&&right):!(left||right))return;
      best={d,i,j};
    }));
    if(!best)fail('a hole does not lie inside the outline');
    const {i,j}=best;idx=[...idx.slice(0,j+1),...hole.slice(i),...hole.slice(0,i+1),...idx.slice(j)];
    edges.push([idx[j],hole[i]]);
  }
  return idx;
}
// An [x, y] outline pushed along Z, centred on center. bevel rounds the edges of both faces. holes are outlines inside it.
function extrude({name='extrude',material=0,outline,holes=[],depth,center=[0,0,0],bevel=0}){
  if(!Array.isArray(outline)||outline.length<3)fail('extrude outline needs three or more [x, y] points');
  outline.forEach(p=>vec(p,2,'outline point'));vec(center,3,'extrude center');if(!(num(depth,'depth')>0))fail('extrude depth must be positive');
  if(!Array.isArray(holes))fail('extrude holes must be a list of outlines');
  holes.forEach(q=>{if(!Array.isArray(q)||q.length<3)fail('a hole needs three or more [x, y] points');q.forEach(p=>vec(p,2,'hole point'));});
  const o=[],next=[],prev=[],loops=[outline,...holes].map((loop,k)=>{
    let l=loop.filter((p,i)=>{const q=loop[(i+1)%loop.length];return Math.hypot(p[0]-q[0],p[1]-q[1])>1e-6;});
    if((area(l)<0)===(k===0))l=[...l].reverse();
    const at=l.map((p,i)=>{o.push(p);return o.length-1;});
    at.forEach((q,i)=>{next[q]=at[(i+1)%at.length];prev[q]=at[(i+at.length-1)%at.length];});return at;
  });
  const n=o.length,b=Math.max(0,Math.min(bevel,depth*.45));
  const inset=e=>o.map((p,i)=>{
    const a=o[prev[i]],c=o[next[i]],u=unit([p[0]-a[0],p[1]-a[1]]),v=unit([c[0]-p[0],c[1]-p[1]]);
    const m=[-u[1]-v[1],u[0]+v[0]],l=Math.max(.35,1+dot(u,v));
    return [p[0]+m[0]*e/l,p[1]+m[1]*e/l];
  });
  const tri=triangulate(o,bridge(o,loops)),h=depth/2,rings=[],pos=[],ind=[],R=b>=1?3:1;
  if(b)for(let k=0;k<=R;k++){const w=PI/2*k/R;rings.push([k===R?o:inset(b*(1-Math.sin(w))),-h+b*(1-Math.cos(w))]);}else rings.push([o,-h]);
  for(const [r,z] of [...rings].reverse())rings.push([r,-z]);
  for(const [r,z] of rings)for(const [x,y] of r)pos.push([x+center[0],y+center[1],z+center[2]]);
  for(let j=0;j<rings.length-1;j++)for(let i=0;i<n;i++){const A=j*n+i,B=j*n+next[i];ind.push(A,B,B+n,A,B+n,A+n);}
  const t=(rings.length-1)*n;
  for(let i=0;i<tri.length;i+=3){const [A,B,C]=[tri[i],tri[i+1],tri[i+2]];ind.push(A,C,B,A+t,B+t,C+t);}
  return new Part(name,material,pos,ind);
}
// Rounds the corners of a path.
function curved(path,bend,closed){
  if(!Array.isArray(path)||path.length<2)fail('a path needs two or more points');
  path.forEach(p=>vec(p,3,'path point'));
  const pts=[],N=path.length;
  path.forEach((p,i)=>{
    if((!closed&&(i===0||i===N-1))||bend<=0){pts.push(p);return;}
    const a=sub(path[(i+N-1)%N],p),c=sub(path[(i+1)%N],p),u=unit(a),v=unit(c),ang=Math.acos(Math.max(-1,Math.min(1,dot(u,v))));
    if(ang>3.13||ang<.02){pts.push(p);return;}
    const cut=Math.min(bend/Math.tan(ang/2),Math.hypot(...a)*.49,Math.hypot(...c)*.49),r=cut*Math.tan(ang/2);
    const mid=add(p,mul(unit(add(u,v)),r/Math.sin(ang/2))),s=sub(add(p,mul(u,cut)),mid),e=sub(add(p,mul(v,cut)),mid),w=PI-ang,k=Math.max(3,Math.ceil(w/.16));
    for(let j=0;j<=k;j++){const t=j/k;pts.push(add(mid,add(mul(s,Math.sin((1-t)*w)/Math.sin(w)),mul(e,Math.sin(t*w)/Math.sin(w)))));}
  });
  return pts.filter((p,i)=>!i||Math.hypot(...sub(p,pts[i-1]))>1e-6);
}
// How far along the path each point is, and the model axis the path mostly follows.
function lengths(pts,closed){
  const at=[0],run=[0,0,0];(closed?[...pts,pts[0]]:pts).forEach((p,i,l)=>{if(i){const d=sub(p,l[i-1]);at.push(at[i-1]+Math.hypot(...d));d.forEach((v,k)=>run[k]+=Math.abs(v));}});
  return {at,axis:run.indexOf(Math.max(...run))};
}
// A leaning end is cut level with the floor by sliding its points along the bar.
const cut=(p,end,dir,on)=>on&&Math.abs(dir[1])>.2?add(p,mul(dir,(end[1]-p[1])/dir[1])):p;
const laid=(axis,l,a,b)=>{const p=[0,0,0];p[axis]=l;p[(axis+1)%3]=a;p[(axis+2)%3]=b;return p;};
// A round tube along 3D points. bend rounds the corners.
function tube({name='tube',material=0,path,radius,bend=0,closed=false,segments=20,level=false}){
  if(!(num(radius,'radius')>0))fail('tube radius must be positive');
  const pts=curved(path,num(bend,'bend'),closed),{at:L,axis}=lengths(pts,closed),rest=[];
  const M=pts.length,n=Math.max(8,Math.min(48,Math.round(segments))),pos=[],ind=[];
  const dirs=pts.map((p,i)=>unit(sub(pts[closed?(i+1)%M:Math.min(M-1,i+1)],pts[closed?(i+M-1)%M:Math.max(0,i-1)])));
  let side=unit(cross(dirs[0],Math.abs(dirs[0][1])<.9?[0,1,0]:[1,0,0]));
  pts.forEach((p,i)=>{
    side=unit(sub(side,mul(dirs[i],dot(side,dirs[i]))));const up=cross(dirs[i],side);
    for(let k=0;k<n;k++){const t=2*PI*k/n;pos.push(cut(add(p,add(mul(side,radius*Math.cos(t)),mul(up,radius*Math.sin(t)))),p,dirs[i],level&&!closed&&(i===0||i===M-1)));rest.push(laid(axis,L[i],radius*Math.cos(t),radius*Math.sin(t)));}
  });
  const rows=closed?M:M-1;
  // A closed path is joined with the offset that lines the last ring up with the first.
  let turn=0;
  if(closed){let best=1e99;for(let k=0;k<n;k++){const d=Math.hypot(...sub(pos[(M-1)*n],pos[k]));if(d<best){best=d;turn=k;}}
    for(let k=0;k<n;k++){const t=2*PI*k/n;pos.push([...pos[(k+turn)%n]]);rest.push(laid(axis,L[M],radius*Math.cos(t),radius*Math.sin(t)));}}
  for(let i=0;i<rows;i++)for(let k=0;k<n;k++){
    const at=q=>(i+1)*n+q,a=i*n+k,b=i*n+(k+1)%n;
    ind.push(a,b,at((k+1)%n),a,at((k+1)%n),at(k));
  }
  if(!closed)for(const [i,flip] of [[0,1],[M-1,0]]){const c=pos.length;pos.push(pts[i]);rest.push(laid(axis,L[i],0,0));for(let k=0;k<n;k++){const a=i*n+k,b=i*n+(k+1)%n;ind.push(...(flip?[c,b,a]:[c,a,b]));}}
  const part=new Part(name,material,pos,ind,rest);part.along=axis;return part;
}
// A flat or shaped bar along 3D points: bent plywood, frames, flat steel, mouldings, tapered legs.
// width is measured towards wide (by default square to the plane of the path), thickness across it.
function sweep({name='sweep',material=0,path,width,thickness,section,wide,radius=1,bend=0,taper=[1,1],closed=false,level=false}){
  if(!section&&!(num(width,'width')>0&&num(thickness,'thickness')>0))fail('sweep width and thickness must be positive');
  vec(taper,2,'taper');if(Math.min(...taper)<=0)fail('taper must be positive');
  let shape=section??roundedRect(width,thickness,Math.max(.05,num(radius,'radius')),radius>.3?3:1);
  if(!Array.isArray(shape)||shape.length<3)fail('sweep section needs three or more [across, up] points');shape.forEach(p=>vec(p,2,'section point'));
  shape=shape.filter((p,i)=>{const q=shape[(i+1)%shape.length];return Math.hypot(p[0]-q[0],p[1]-q[1])>1e-6;});if(area(shape)<0)shape=[...shape].reverse();
  const pts=curved(path,num(bend,'bend'),closed),M=pts.length,n=shape.length,{at:L,axis}=lengths(pts,closed),pos=[],rest=[],ind=[];
  const go=pts.map((p,i)=>unit(sub(pts[(i+1)%M],p))),dir=i=>!closed&&i===M-1?go[M-2]:go[i],before=i=>i?go[i-1]:closed?go[M-1]:go[0];
  if(wide===undefined){
    // The normal of the plane the path lies in; a straight path faces sideways or, if it runs sideways, forwards.
    let best=[0,0,0];for(let i=1;i<M;i++){const c=cross(go[0],dir(i));if(Math.hypot(...c)>Math.hypot(...best))best=c;}
    wide=Math.hypot(...best)>.02?unit(best):Math.abs(go[0][0])<.9?[1,0,0]:[0,0,1];
    const k=wide.map(Math.abs).indexOf(Math.max(...wide.map(Math.abs)));if(wide[k]<0)wide=mul(wide,-1);
  }else wide=unit(vec(wide,3,'wide'));
  for(let i=0;i<M+(closed?1:0);i++){
    const j=i%M,a=before(j),b=dir(j),t=unit(add(a,b)),side=sub(wide,mul(t,dot(wide,t)));
    if(Math.hypot(...side)<.05)fail('sweep "'+name+'": wide points along the path; choose another direction');
    // At a sharp corner the section is stretched, as a mitre joint is.
    const s=unit(side),up=cross(t,s),m=1/Math.max(.35,dot(t,b)),turn=sub(b,mul(t,dot(b,t))),lean=Math.hypot(...turn)>1e-6?unit(turn):null,k=closed?1:taper[0]+(taper[1]-taper[0])*L[i]/L[M-1];
    for(const [x,y] of shape){
      let d=add(mul(s,x*k),mul(up,y*k));if(lean)d=add(d,mul(lean,dot(d,lean)*(m-1)));
      pos.push(cut(add(pts[j],d),pts[j],b,level&&!closed&&(i===0||i===M-1)));rest.push(laid(axis,L[i],x*k,y*k));
    }
  }
  const rows=closed?M:M-1,tri=triangulate(shape);
  for(let i=0;i<rows;i++)for(let k=0;k<n;k++){const a=i*n+k,b=i*n+(k+1)%n;ind.push(a,b,b+n,a,b+n,a+n);}
  if(!closed)for(let i=0;i<tri.length;i+=3){const [A,B,C]=tri.slice(i,i+3),t=(M-1)*n;ind.push(A,C,B,A+t,B+t,C+t);}
  const part=new Part(name,material,pos,ind,rest);part.along=axis;return part;
}
// A curved sheet of even thickness through point(u,v): moulded seats and backs, draped or pleated cloth, shades.
// closeU joins u=1 to u=0. The material's x runs along u and its y along v.
function sheet({name='sheet',material=0,point,thickness,steps=[48,32],closeU=false}){
  if(typeof point!=='function')fail('sheet needs a point function');if(!(num(thickness,'thickness')>0))fail('sheet thickness must be positive');vec(steps,2,'steps');
  const [nu,nv]=steps.map(s=>Math.max(2,Math.min(400,Math.round(s)))),w=nu+1,P=[],U=[],V=[],normal=[];
  for(let j=0;j<=nv;j++)for(let i=0;i<=nu;i++)P.push(closeU&&i===nu?[...P[j*w]]:vec(point(i/nu,j/nv),3,'sheet point'));
  P.forEach((p,k)=>{const i=k%w;U.push(i?U[k-1]+Math.hypot(...sub(p,P[k-1])):0);V.push(k>=w?V[k-w]+Math.hypot(...sub(p,P[k-w])):0);});
  P.forEach((p,k)=>{
    const i=k%w,j=(k-i)/w,l=i?k-1:closeU?k+nu-1:k,r=i<nu?k+1:closeU?k-nu+1:k;
    normal.push(cross(sub(P[r],P[l]),sub(P[j<nv?k+w:k],P[j?k-w:k])));
  });
  // Where a whole row meets in one point, it takes the average direction of the next row.
  for(const [j,q] of [[0,1],[nv,nv-1]]){const row=P.slice(j*w,j*w+w);if(row.every(p=>Math.hypot(...sub(p,row[0]))<1e-3)){const s=normal.slice(q*w,q*w+w).reduce((a,b)=>add(a,unit(b)),[0,0,0]);for(let i=0;i<w;i++)normal[j*w+i]=s;}}
  const pos=[],rest=[],ind=[],S=P.length;
  for(const s of [.5,-.5])P.forEach((p,k)=>{pos.push(add(p,mul(unit(normal[k]),s*thickness)));rest.push([U[k],V[k],s*thickness]);});
  for(let j=0;j<nv;j++)for(let i=0;i<nu;i++){const a=j*w+i,b=a+1,c=a+w,d=c+1;ind.push(a,b,d,a,d,c,a+S,d+S,b+S,a+S,c+S,d+S);}
  const wall=(a,b)=>ind.push(a,a+S,b+S,a,b+S,b);
  for(let i=0;i<nu;i++){wall(i,i+1);wall(nv*w+i+1,nv*w+i);}
  if(!closeU)for(let j=0;j<nv;j++){wall((j+1)*w,j*w);wall(j*w+nu,(j+1)*w+nu);}
  return new Part(name,material,pos,ind,rest);
}
// Triangles given directly, wound counter-clockwise seen from outside.
function mesh({name='mesh',material=0,positions,indices}){
  if(!Array.isArray(positions)||!Array.isArray(indices)||indices.length%3)fail('mesh needs positions and triangle indices');
  positions.forEach(p=>vec(p,3,'mesh position'));
  if(indices.some(i=>!Number.isInteger(i)||i<0||i>=positions.length))fail('a mesh index is out of range');
  return new Part(name,material,positions.map(p=>[...p]),[...indices]);
}
const roundedRect=(w,h,r,n=8)=>{
  r=Math.max(.01,Math.min(r,w/2-.001,h/2-.001));const out=[];
  for(const [sx,sy,a] of [[1,1,0],[-1,1,90],[-1,-1,180],[1,-1,270]])for(let i=0;i<=n;i++){const t=(a+90*i/n)*PI/180;out.push([sx*(w/2-r)+r*Math.cos(t),sy*(h/2-r)+r*Math.sin(t)]);}
  return out;
};
// power 2 is an ellipse; 4 is a soft rounded rectangle.
const superellipse=(w,h,power=4,n=96)=>Array.from({length:n},(_,i)=>{const t=2*PI*i/n,c=Math.cos(t),s=Math.sin(t),r=(Math.abs(c)**power+Math.abs(s)**power)**(-1/power);return [w/2*r*c,h/2*r*s];});

// What the object can do. The application reads these; they are checked against the geometry outside.
const uses={},oneOf=(v,list,what)=>list.includes(v)?v:fail(what+' must be one of '+list.join(', '));
function seatAt({kind='chair',height,back,front,width,tilt=0}){uses.seat={kind:oneOf(kind,['chair','sofa','bed'],'seatAt kind'),height:num(height,'height'),back:num(back,'back'),front:num(front,'front'),width:num(width,'width'),tilt:Math.max(0,Math.min(45,num(tilt,'tilt')))};}
function supportAt({kind='table',heights}){
  if(!Array.isArray(heights)||!heights.length||heights.length>30)fail('supportAt needs heights, a list of 1 to 30 numbers');
  uses.support={kind:oneOf(kind,['table','cabinet','tvstand','storage','shelf'],'supportAt kind'),heights:heights.map(h=>num(h,'a height'))};
}
function railAt({length,top,z=0}){uses.rail={length:num(length,'length'),top:num(top,'top'),z:num(z,'z')};}
function hookAt(p){uses.hook=vec(p,3,'hookAt');}
function lightAt({kind='omni',at,angle=60,lumens=600,kelvin=3000,shade=null}){
  uses.light={kind:oneOf(kind,['omni','spot'],'lightAt kind'),at:vec(at,3,'at'),angle:Math.max(5,Math.min(80,num(angle,'angle'))),lumens:Math.max(10,Math.min(5000,num(lumens,'lumens'))),kelvin:Math.max(1800,Math.min(7000,num(kelvin,'kelvin'))),shade:shade&&vec(shade,2,'shade')};
}

Object.assign(globalThis,{seatAt,supportAt,railAt,hookAt,lightAt,material,library,surface,texture,noise,fbm,box,cushion,upholstered,lathe,extrude,tube,sweep,sheet,mesh,roundedRect,superellipse});
globalThis.__finish=()=>JSON.stringify({uses,materials,textures,meshes:meshes.map(({name,material,pos,ind,along,rest})=>({name,material,pos,ind,along,rest}))});
})();
