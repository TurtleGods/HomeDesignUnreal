// Linear ridge colour and integer ribs per seamless tile.
export function corduroy(N,WALES,base,legacyChannels=false){
  const PITCH=N/WALES;
  const {PI,sin,cos,abs,sqrt,floor,min,max}=Math, tau=2*PI;
  const hash=(x,y,s)=>{
    let h=Math.imul(x,374761393)^Math.imul(y,668265263)^Math.imul(s,1274126177);
    h=Math.imul(h^h>>>13,1274126177);
    return ((h^h>>>16)>>>0)/4294967295;
  };
  // Value noise that repeats every `period` cells, so the tile has no seam.
  function noise(x,y,cell,seed){
    const px=N/cell, gx=x/cell, gy=y/cell, x0=floor(gx), y0=floor(gy);
    const fx=gx-x0, fy=gy-y0, sx=fx*fx*(3-2*fx), sy=fy*fy*(3-2*fy);
    const at=(i,j)=>hash(((i%px)+px)%px,((j%px)+px)%px,seed);
    return (at(x0,y0)*(1-sx)+at(x0+1,y0)*sx)*(1-sy)+(at(x0,y0+1)*(1-sx)+at(x0+1,y0+1)*sx)*sy;
  }
  const height=new Float32Array(N*N), pile=new Float32Array(N*N);
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    // Wales wander a little along their length and differ slightly in width.
    const wobble=1.6*sin(tau*(y/N*3+noise(x,y,256,1)))+2.2*(noise(x,y,128,2)-.5);
    const t=((x+wobble)/PITCH%1+1)%1, d=abs(2*t-1);
    // A full rounded rib with a narrow, deep channel between neighbours.
    const rib=Math.pow(max(0,cos(PI/2*d)),.8);
    // Cut pile: short fibres, a little longer along the wale than across it.
    const fibre=.55*noise(x,y*.5,2,3)+.3*noise(x,y*.35,4,4)+.15*noise(x,y,16,5);
    const wale=hash(floor((x+wobble)/PITCH+WALES)%WALES,0,6);
    pile[y*N+x]=fibre;
    height[y*N+x]=rib*(.93+.07*wale)+.085*(fibre-.5)*rib+.02*(noise(x,y,64,7)-.5);
  }
  const color=Buffer.alloc(N*N*3), normal=Buffer.alloc(N*N*3), rough=Buffer.alloc(N*N*3);
  const srgb=v=>Math.round(255*max(0,min(1,v<=.0031308?12.92*v:1.055*Math.pow(v,1/2.4)-.055)));
  const depth=PITCH*.26;           // rib height in pixels
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const k=y*N+x, h=height[k];
    const l=height[y*N+(x+N-1)%N], r=height[y*N+(x+1)%N];
    const u=height[((y+N-1)%N)*N+x], d=height[((y+1)%N)*N+x];
    const dx=depth*(l-r)/2, dy=depth*(d-u)/2, f=1/sqrt(1+dx*dx+dy*dy);
    normal[3*k]=Math.round(127.5+127.5*dx*f);
    normal[3*k+1]=Math.round(127.5+127.5*dy*f);
    normal[3*k+2]=Math.round(127.5+127.5*f);
    // The channels are in shadow and show the darker backing; fibre tips catch light.
    const shade=legacyChannels && h<0 ? 0 : (.6+.4*Math.pow(max(0,h),.9))*(.88+.24*pile[k])*(.96+.08*noise(x,y,512,8));
    for(let c=0;c<3;c++)color[3*k+c]=srgb(base[c]*shade*(c===1?.97+.06*pile[k]:1));
    rough.fill(Math.round(255*(.94-.1*h+.05*(pile[k]-.5))),3*k,3*k+3);
  }
  return {color,normal,rough};
}
