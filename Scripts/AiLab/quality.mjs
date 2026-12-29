import {crossings} from './shapes.mjs';

export const limits=[0,1,3];
export const weights={silhouette:30,proportions:20,materials:20,structure:15,details:10,function:5};
const labels=['輪廓','比例','材質','結構','細節','功能'];
export function grade(data){
  const fields=Object.keys(weights);
  if(!data||!['fix','unknown'].every(k=>typeof data[k]==='string')||
    !fields.every(k=>Number.isInteger(data[k])&&data[k]>=0&&data[k]<=weights[k]))
    throw new Error('Invalid review');
  const score=fields.reduce((n,k)=>n+data[k],0);
  if(score<90&&!data.fix.trim())throw new Error('Missing review feedback');
  return {score,points:fields.map((k,i)=>labels[i]+data[k]+'/'+weights[k]).join(' · '),
    fix:data.fix.trim().slice(0,600),unknown:data.unknown.trim().slice(0,300)};
}

// Hard failures cannot be rescued by a visual score. On ties keep the earlier result.
export function prefer(v,best){
  if(!v.sheet||v.failure||v.problems.length)return best;
  if(!best)return v;
  const rank=x=>[x.review?.score??-1,Number(!!x.submitted),-x.notes.length];
  const a=rank(v),b=rank(best);
  const i=a.findIndex((x,j)=>x!==b[j]);
  return i>=0&&a[i]>b[i]?v:best;
}

// Sample vertical solid intervals, not just bounding boxes. Ignore shallow joints.
// This is advisory: nested trim, upholstery and hollow meshes can overlap by design.
export function overlaps(meshes){
  const hits=[];
  if(meshes.length<2)return hits;
  const boxes=meshes.map(m=>{
    const lo=[Infinity,Infinity,Infinity],hi=lo.map(x=>-x);
    for(const p of m.pos)for(let i=0;i<3;i++){lo[i]=Math.min(lo[i],p[i]);hi[i]=Math.max(hi[i],p[i]);}
    return {lo,hi};
  });
  let remaining=1500000;
  for(let i=0;i<boxes.length;i++)for(let j=0;j<i;j++){
    const a=boxes[i],b=boxes[j],lo=a.lo.map((x,k)=>Math.max(x,b.lo[k])),hi=a.hi.map((x,k)=>Math.min(x,b.hi[k]));
    if(lo.some((x,k)=>hi[k]-x<.012||hi[k]-x<.6*Math.min(a.hi[k]-a.lo[k],b.hi[k]-b.lo[k])))continue;
    const [x,y,z]=lo.map((t,k)=>(t+hi[k])/2);
    remaining-=meshes[i].ind.length+meshes[j].ind.length;
    if(remaining<0||hits.length>=4)return hits;
    if([i,j].every(n=>{
      const c=crossings([meshes[n]],x,z).sort((a,b)=>a.y-b.y);
      return c.some((p,k)=>!p.up&&p.y<y-.005&&c[k+1]?.up&&c[k+1].y>y+.005);
    }))hits.push('Possible deep overlap: '+meshes[i].name+' / '+meshes[j].name);
  }
  return hits;
}

export function report(v,count,limit){
  const r=v.review;
  const lines=['本機檢查通過 · 候選 '+v.n+' · '+v.triangles+' 個三角形 · '+v.raw.materials.length+' 種材質'];
  const maps=v.raw.textures??[];
  if(maps.length)lines.push(maps.length+' 張貼圖，最大邊長 '+Math.max(...maps.map(t=>t.n))+' px');
  if(limit)lines.push('獨立審查 '+count+'/'+limit+(r?' · '+r.score+'/100 · '+(r.score>=90?'通過':r.score>=80?'可改善':r.score>=60?'建議修正':'建議重新建模'):' · 此版本未取得評分'));
  else lines.push('快速模式，未進行獨立審查');
  if(r)lines.push(r.points);
  if(r?.fix)lines.push('建議改善：'+r.fix);
  if(r?.unknown)lines.push('照片無法確認：'+r.unknown);
  return lines.join('\n');
}
