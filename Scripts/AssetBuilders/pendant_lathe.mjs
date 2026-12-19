// Radius and elevation in mm. Walk from the underside around the outer lip to the top.
export function turn(meshes,name,material,profile,n=128){
  const m={name,material,pos:[],norm:[],uv:[],ind:[]};
  meshes.push(m);
  const slopes=profile.slice(1).map(([r,y],i)=>Math.atan2(profile[i][0]-r,y-profile[i][1]));
  for(let j=0;j<slopes.length;j++){
    const start=m.pos.length;
    for(let k=j;k<=j+1;k++){
      const [r,y]=profile[k];
      const a=slopes[j], b=slopes[k===j?j-1:j+1]??a;
      const d=Math.atan2(Math.sin(b-a),Math.cos(b-a));
      const angle=a+(Math.abs(d)<.95?d/2:0);
      for(let i=0;i<=n;i++){
        const t=2*Math.PI*(i%n)/n,c=Math.cos(t),s=Math.sin(t);
        m.pos.push([r*c/1000,y/1000,r*s/1000]);
        m.norm.push([Math.cos(angle)*c,Math.sin(angle),Math.cos(angle)*s]);
        m.uv.push([i/n,k/slopes.length]);
      }
    }
    for(let i=start;i<start+n;i++){
      const p=i+n+1;
      if(profile[j][0])m.ind.push(i,p,i+1);
      if(profile[j+1][0])m.ind.push(i+1,p,p+1);
    }
  }
}
