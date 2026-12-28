// Pleated curtain on a rail: one sheet of cloth with wave pleats that open towards the hem, 2750 x 1850 x 140
const voile=material({name:'ivory weave',texture:surface({kind:'weave',color:[.72,.68,.6],second:[.55,.5,.42],scale:.9,relief:.15})});
const white=material({name:'white rail',color:[.8,.8,.8],roughness:.4});
box({name:'rail',material:white,size:[2750,30,24],center:[0,1835,0],radius:3});
// Drawn aside, the same cloth is gathered into a quarter of the width, still under the rail.
const side={left:-1,right:1}[state]??0,part=side?.25:1;
// 14 pleats. They are regular at the heading and wander a little lower down, as hanging cloth does.
sheet({name:'curtain',material:voile,thickness:2,steps:[336,10],point:(u,v)=>{
  const w=2*Math.PI*14*u+.5*v*Math.sin(2*Math.PI*3*u+1);
  return [side*1372*(1-part)+(2*u-1)*1372*part,1822*(1-v),(53+16*v)*Math.sin(w)];
}});
