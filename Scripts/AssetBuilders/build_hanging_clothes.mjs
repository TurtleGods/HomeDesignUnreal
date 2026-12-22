import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {encodeGlb,png} from './furniture_assets.mjs';
import {turn} from './pendant_lathe.mjs';

// The hangers and garments are a pack of their own; the oak texture is borrowed from a lounge chair.
const root=new URL('../../SourceAssets/model-packs/clothes/',import.meta.url);
const lounge=new URL('../../SourceAssets/model-packs/lounge/',import.meta.url);
const read=(file,from=root)=>fs.readFileSync(new URL(file,from));
const json=b=>JSON.parse(b.subarray(20,20+b.readUInt32LE(12)));
function save(file,data){
  if(process.argv.includes('--check'))assert(read(file).equals(Buffer.from(data)),file);
  else fs.writeFileSync(new URL(file,root),data);
}
const chair=read('models/oak-tube-chair-525.glb',lounge), doc=json(chair);
const view=doc.bufferViews[doc.images[0].bufferView];
const offset=28+chair.readUInt32LE(12)+view.byteOffset;
const oak=chair.subarray(offset,offset+view.byteLength);
const {PI,sin,cos,abs,sqrt,exp}=Math;
const tau=2*PI, mix=(a,b,t)=>a+(b-a)*t;
const unit=a=>a.map(x=>x/Math.hypot(...a));
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([a,b,c],[d,e,f])=>[b*f-c*e,c*d-a*f,a*e-b*d];
const catalog=JSON.parse(read('catalog.json'));

// Millimetres, Y up. The hook's inside crown is the hanging contact point.
for(const [style,id,name] of [
  ['empty','oak-hanger-42','淺橡木空衣架 42 cm'],
  ['tee','oak-hanger-white-tee','木衣架・白色短袖 T 恤'],
  ['shirt','oak-hanger-blue-shirt','木衣架・淺藍長袖襯衫'],
  ['knit','oak-hanger-ivory-knit','木衣架・米白針織毛衣']
]){
  const knit=style==='knit', tee=style==='tee', shirt=style==='shirt';
  const meshes=[],textures=[oak];
  const materials=[doc.materials[0],{name:'Satin steel hook',pbrMetallicRoughness:{
    baseColorFactor:[.68,.7,.72,1],metallicFactor:.92,roughnessFactor:.26}}];
  function grid(name,material,n,m,fn,flip=false,wrap=false){
    const mesh={name,material,pos:[],norm:[],uv:[],ind:[]};
    const {pos,norm,uv,ind}=mesh;
    for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
      const p=fn(i/n,j/m);
      pos.push(p);
      uv.push(material===0?[.5+p[1]/260,i/n]:material===2?[p[0]/144,-p[1]/144]:[i/n,j/m]);
    }
    for(let j=0;j<=m;j++)for(let i=0;i<=n;i++){
      const k=j*(n+1)+i,l=k+n+1;
      const du=sub(pos[i<n?k+1:wrap?k-n+1:k],pos[i?k-1:wrap?k+n-1:k]);
      const dv=sub(pos[j<m?l:k],pos[j?k-n-1:k]);
      norm.push(unit(flip?cross(dv,du):cross(du,dv)));
      if(i<n&&j<m)ind.push(...(flip?[k,l,k+1,l,l+1,k+1]:[k,k+1,l,l,k+1,l+1]));
    }
    meshes.push(mesh);
  }
  // Rounded shoulder beam and lower trouser bar.
  grid('Oak shoulders',0,32,128,(u,v)=>{
    const x=420*v-210,t=abs(x)/210;
    const r=sqrt(Math.max(.0001,1-Math.max(0,(abs(x)-198)/12)**2));
    const y=-93-73*(sqrt(x*x+900)-30)/182.132;
    return [x,y+(11+5*exp(-t*t*30))*cos(tau*u)*r,(8+5*t*t)*sin(tau*u)*r];
  },false,true);
  grid('Oak crossbar',0,24,2,(u,v)=>[390*v-195,-166+6*cos(tau*u),6*sin(tau*u)],false,true);
  const bar=meshes.at(-1);
  // Close the bar ends under the shoulder beam.
  for(const start of [0,50]){
    const k=bar.pos.length;
    for(let i=0;i<24;i++){
      bar.pos.push(bar.pos[start+i]);
      bar.norm.push([start?1:-1,0,0]);
      bar.uv.push([.5+.5*cos(tau*i/24),.5+.5*sin(tau*i/24)]);
      if(i>=2)bar.ind.push(k,...(start?[k+i-1,k+i]:[k+i,k+i-1]));
    }
  }
  const path=t=>{
    if(t<0){
      const a=t+1;
      return [-88+64*a,-22*a*a*(3-2*a)];
    }
    return [-24+22*sin(t),-22*cos(t)];
  };
  grid('Hook',1,24,100,(u,v)=>{
    const t=mix(-1,PI+.3,v),[y,z]=path(t);
    const [dy,dz]=unit(sub(path(t+.0001),path(t-.0001)));
    return [2*cos(tau*u),y+2*dz*sin(tau*u),z-2*dy*sin(tau*u)];
  },false,true);
  function lathe(name,slot,profile,x,y,z,front=false){
    turn(meshes,name,slot,profile,24);
    const m=meshes.at(-1);
    m.pos=m.pos.map(([a,b,c])=>front?[x+1000*a,y-1000*c,z+1000*b]:[x+1000*a,y+1000*b,z+1000*c]);
    if(front)m.norm=m.norm.map(([a,b,c])=>[a,-c,b]);
  }
  lathe('Ferrule',1,[[0,0],[4,0],[4,5],[3,6],[0,6]],0,-79,0);
  lathe('Hook tip',1,Array.from({length:13},(_,i)=>[i===0||i===12?0:2.45*sin(PI*i/12),-2.45*cos(PI*i/12)]),0,...path(PI+.3));

  if(style!=='empty'){
    // A single textile slot covers the garment, edging and cuffs.
    const rgb=Buffer.alloc(288*288*3);
    for(let y=0;y<288;y++)for(let x=0;x<288;x++){
      const weave=knit? .93+.055*cos(tau*x/8)+.06*cos(tau*y/6+2.4*abs(sin(PI*x/8)))
        :.97+.022*cos(PI*x)*cos(PI*y)+.008*sin(tau*y/9);
      const color=shirt?[169,201,230]:knit?[246,232,204]:[250,249,246];
      color.forEach((c,k)=>rgb[(288*y+x)*3+k]=Math.min(255,c*weave));
    }
    textures.push(png(288,288,rgb));
    materials.push({name:shirt?'Blue cotton':knit?'Ivory wool':'White jersey',doubleSided:true,
      pbrMetallicRoughness:{baseColorTexture:{index:1},roughnessFactor:.93,metallicFactor:0}});
    const length=shirt?805:knit?702:748;
    const neck=shirt?68:knit?83:92;
    const arm=.30;
    // Front and back panels share shoulder, sleeve and side seams.
    // About 20,000 triangles of cloth per garment. A sleeve has the body's rows
    // above the armhole (rows x arm), so the two meet vertex for vertex.
    for(const side of [1,-1]){
      function body(u,v){
        const a=abs(u),x=u*(216+10*sin(PI*v)+(knit?14*sin(PI*v)-17*v**9:shirt?-11*sin(PI*v):6*v));
        const q=sqrt(Math.max(0,1-(216*u/neck)**2));
        const shoulder=-76-62*a**1.28;
        const top=shoulder-q*(side<0?7:shirt?70:knit?49:64);
        const hem=-length+(shirt?57*a**3:5*sin(7*u)+3*cos(13*u));
        const y=mix(top,hem,v);
        const folds=sin(12*u+1.8*v+2*sin(4*u+v*3))+.38*sin(25*u-2.8*v+sin(6*v+u*9))+.19*cos(36*u+v*4);
        const depth=(knit?49:38)+8*sin(PI*v)+(knit?7:4.5)*folds+5*sin(11*v+u*5)+3*sin(25*v+u*9)*a**3;
        const edge=sqrt(Math.max(0,1-a**6));
        const z=side*(edge*depth*(1-exp(-v*43))+q*32*exp(-v*43));
        return [x,y,z];
      }
      // The armhole seam opens into the sleeve, so there is depth at the shoulder.
      function panel(u,v){
        const p=body(u,v);
        if(v<arm)p[2]+=side*abs(u)**6*32*sin(PI*v/arm);
        return p;
      }
      grid('Body '+side,2,70,50,(s,v)=>panel(s*2-1,v),side>0);
      function trim(name,lo,hi,amount){
        grid(name,2,70,4,(s,t)=>{
          const u=2*s-1,p=panel(u,mix(lo,hi,t));
          p[2]+=side*(1.5+amount*sin(PI*t))*sqrt(1-u*u);
          return p;
        },side>0);
      }
      trim('Hem band',knit?.91:.978,1,knit?2.5:1);
      for(const sign of [-1,1]){
        function sleeve(t,v){
          const seam=panel(sign,arm*v);
          const w=tee?338:knit?303:292;
          const cuffY=tee?-325:knit?-714:-782;
          const endX=sign*(w-(tee?101:knit?87:82)*v);
          const x=mix(seam[0],endX,t)+sign*(tee?22:71)*sin(PI*t)*(1-.78*v);
          const y=mix(seam[1],cuffY-(tee?71:14)*v,t)-(tee?0:45)*sin(PI*t)*(1-v);
          const z=side*sin(PI*v)*(32+(knit?14:5)*sin(PI*t)+5*sin(17*t+5*v)*sin(PI*t)-10*t**6);
          return [x,y,z];
        }
        grid('Sleeve '+sign+' '+side,2,tee?16:28,15,sleeve,sign===side);
        grid('Cuff '+sign+' '+side,2,6,15,(s,v)=>{
          const p=sleeve(mix(tee?.925:.89,1,s),v);
          p[2]+=side*sin(PI*v)*(2+1.2*sin(PI*s));
          return p;
        },sign===side);
      }
      if(!shirt){
        grid('Crew neck',2,32,4,(s,t)=>{
          const u=(2*s-1)*neck/216;
          const p=panel(u,.024*t);
          p[2]+=side*(2+2*sin(PI*t))*sin(PI*s);
          return p;
        },side>0);
      }
      if(shirt&&side===1){
        grid('Button placket',2,4,50,(s,v)=>{
          const p=panel((s-.5)*.114,v);
          p[2]+=2+sin(PI*s);
          return p;
        },true);
        materials.push({name:'Pearl buttons',pbrMetallicRoughness:{baseColorFactor:[.94,.94,.91,1],roughnessFactor:.33,metallicFactor:0}});
        for(let i=0;i<7;i++){
          const [x,y,z]=panel(0,.064+i*.14);
          lathe('Button '+i,3,[[0,0],[5,0],[5,2],[4,3],[0,3]],x,y,z+3,true);
        }
        for(const sign of [-1,1]){
          function collar(s,t){
            const x=sign*mix(6+51*s,44+51*s,t);
            const y=mix(-144+63*s,-203+88*s,t);
            return [x,y,40+12*t+6*sin(PI*s)-39*s**4*(1-t)];
          }
          grid('Folded collar '+sign,2,16,10,collar,sign>0);
          grid('Collar stand '+sign,2,16,4,(s,t)=>{
            const p=panel(sign*s*neck/216,0),q=collar(s,0);
            return p.map((c,i)=>mix(c,q[i],t));
          },sign>0);
        }
      }
    }
  }
  const bounds=[0,1,2].map(i=>{
    const a=meshes.flatMap(m=>m.pos.map(p=>p[i]));
    return [Math.min(...a),Math.max(...a)];
  });
  const origin=bounds.map(([a,b],i)=>i===1?a:(a+b)/2);
  for(const m of meshes){
    m.pos=m.pos.map(p=>sub(p,origin).map(v=>v/1000));
    assert(m.norm.every(n=>Math.abs(Math.hypot(...n)-1)<1e-6),m.name);
  }
  const def={id,name,file:'models/'+id+'.glb',dimensions_m:bounds.map(([a,b])=>+(0.001*(b-a)).toFixed(6)),
    properties:{type:'object',can_sit:false,can_be_hung:true,
      hook_x_ratio:0,hook_y_ratio:(-4-origin[1])/(bounds[1][1]-bounds[1][0]),hook_z_ratio:0},accuracy:'visual approximation',
    construction:{hanger_width_mm:420,style,hook_contact_m:sub([0,-4,0],origin).map(v=>+(v/1000).toFixed(6))}};
  const glb=encodeGlb(def,meshes,materials,textures);
  def.sha256=createHash('sha256').update(glb).digest('hex');
  save(def.file,glb);
  save('source/'+id+'.json',JSON.stringify(def,null,2)+'\n');
  const i=catalog.models.findIndex(m=>m.id===id);
  if(i<0)catalog.models.push(def);else catalog.models[i]=def;
  console.log(id,def.dimensions_m,glb.length);
}
save('catalog.json',JSON.stringify(catalog,null,2)+'\n');
