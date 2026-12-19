const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=v=>{const l=Math.hypot(...v);return v.map(x=>x/(l||1));};
export function roundedBox(meshes,name,size,center,material=0,r=.0005,n=4){
  r=Math.min(r,...size.map(x=>x/3));
  const m={name,material,pos:[],norm:[],uv:[],ind:[]};meshes.push(m);
  const half=size.map(x=>x/2),inner=half.map(x=>x-r);
  for(let axis=0;axis<3;axis++)for(const sign of [-1,1]){
    const u=(axis+1)%3,v=(axis+2)%3,first=m.pos.length;
    const count=k=>k===1?n:4,nu=count(u),nv=count(v);
    for(let j=0;j<=nv;j++)for(let i=0;i<=nu;i++){
      const p=[0,0,0];p[axis]=sign*half[axis];const coord=(k,t)=>t===0?-half[k]:t===1?half[k]:count(k)===4?Math.sign(t-.5)*inner[k]:(2*t-1)*half[k];p[u]=coord(u,i/nu);p[v]=coord(v,j/nv);
      const q=p.map((x,k)=>Math.max(-inner[k],Math.min(inner[k],x))),normal=unit(sub(p,q));
      m.pos.push(q.map((x,k)=>center[k]+x+normal[k]*r));m.norm.push(normal);m.uv.push([.5+p[u]/size[u],.5+p[v]/size[v]]);
      if(i<nu&&j<nv){const a=first+j*(nu+1)+i,b=a+1,c=a+nu+1,d=c+1;
        if(sign>0)m.ind.push(a,b,d,a,d,c);else m.ind.push(a,d,b,a,c,d);}
    }
  }
}
