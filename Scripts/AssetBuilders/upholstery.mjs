import assert from 'node:assert/strict';
const {hypot}=Math;
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const unit=v=>v.map(x=>x/hypot(...v));
const sub=(a,b)=>a.map((x,i)=>x-b[i]);
const cross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];

export function makeCushion(meshes,tile,name,material,side,lo,hi,radii,deform,steps){
  const m={name,material,pos:[],norm:[],uv:[],ind:[]};
  const size=sub(hi,lo);
  // Elliptic fillets with independent radii on the inside and outside.
  // All six patches sample the same map, including their common boundaries.
  function shape(p){
    const core=p.map(x=>clamp(x,-.52,.52));
    const d=sub(p,core),dir=unit(d);
    const xyz=p.map((x,k)=>{
      const [r0,r1]=radii[k];
      return r0+(core[k]/1.04+.5)*(size[k]-r0-r1)+dir[k]*(x<0?r0:r1);
    });
    return deform(xyz,...xyz.map((x,k)=>x/size[k]));
  }
  for(let axis=0;axis<3;axis++)for(const sign of [-1,1]){
    const u=(axis+1)%3,v=(axis+2)%3,start=m.pos.length;
    const nx=steps[u],ny=steps[v];
    for(let j=0;j<=ny;j++)for(let i=0;i<=nx;i++){
      const p=[0,0,0];
      p[axis]=sign;p[u]=2*i/nx-1;p[v]=2*j/ny-1;
      m.pos.push(shape(p));
      m.uv.push([0,0]);
      if(i<nx&&j<ny){
        const a=start+j*(nx+1)+i,b=a+1,c=a+nx+1,d=c+1;
        if(sign*side>0)m.ind.push(a,b,d,a,d,c);
        else m.ind.push(a,d,b,a,c,d);
      }
    }
    // Arc-length coordinates retain a uniform pile size over rounded edges.
    for(let j=0;j<=ny;j++)for(let i=0;i<=nx;i++){
      const k=start+j*(nx+1)+i;
      for(const [channel,step] of [[0,i?1:0],[1,j?nx+1:0]]){
        if(step)m.uv[k][channel]=m.uv[k-step][channel]+hypot(...sub(m.pos[k],m.pos[k-step]))/tile;
      }
    }
  }
  // Fit the soft crown and taper to the physical envelope before shading.
  const fit=[];
  for(let k=0;k<3;k++){
    const values=m.pos.map(p=>p[k]),min=Math.min(...values),span=Math.max(...values)-min;
    fit.push([min,span]);
    for(const p of m.pos)p[k]=(lo[k]+size[k]*(p[k]-min)/span)*(k===0?side:1)/1000;
  }
  const welded=new Map(),edges=new Map();
  const keys=m.pos.map(p=>p.map(x=>Math.round(x*1e7)).join(','));
  for(const key of keys)welded.set(key,[0,0,0]);
  for(let i=0;i<m.ind.length;i+=3){
    const tri=m.ind.slice(i,i+3),[a,b,c]=tri.map(k=>m.pos[k]);
    const face=unit(cross(sub(b,a),sub(c,a)));
    assert(face.every(Number.isFinite),name);
    for(let j=0;j<3;j++){
      const key=keys[tri[j]],next=keys[tri[(j+1)%3]],n=welded.get(key);
      const edge=key+'>'+next;
      assert(!edges.has(edge));edges.set(edge,next+'>'+key);
      for(let k=0;k<3;k++)n[k]+=face[k];
    }
  }
  for(const inverse of edges.values())assert(edges.has(inverse),name);
  m.norm=keys.map(key=>unit(welded.get(key)));
  assert(m.norm.flat().every(Number.isFinite));
  meshes.push(m);
  // Sample fitted surface for piping and other sewn details.
  return p=>shape(p).map((x,k)=>(lo[k]+size[k]*(x-fit[k][0])/fit[k][1])*(k===0?side:1)/1000);

}
