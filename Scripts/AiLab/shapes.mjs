// Sizes the user measured that belong to a function, such as the height of the seat: told to the AI, then checked
// against the model. form is {seatHeight,seatDepth,seatWidth,railHeight} in millimetres. The outline of the object
// is not asked for: the AI reads it from the photos.
const Measures=[
  ['seatHeight','sit','The seat\'s surface is',' mm above the floor',raw=>raw.uses?.seat?.height,1,'height'],
  ['seatDepth','sit','The seat is',' mm deep from the backrest to its front edge',raw=>raw.uses?.seat&&raw.uses.seat.front-raw.uses.seat.back,-1,'front minus back'],
  ['seatWidth','sit','The seat is',' mm wide between the arms',raw=>raw.uses?.seat?.width,-1,'width'],
  ['railHeight','rail','The top of the rail is',' mm above the floor',raw=>raw.uses?.rail?.top,1,'top']
];
export const measureBrief=(form,need)=>{
  const said=Measures.filter(([k,f])=>form[k]&&need.includes(f)).map(([k,,a,b])=>`${a} ${form[k]}${b}.`);
  return said.length?'\nThe user also measured: '+said.join(' '):'';
};
export function measureProblems(form,need,raw,checked){
  const out=[];
  for(const [k,f,a,b,get,level,name] of Measures){
    const got=get(raw);if(!form[k]||!need.includes(f)||got==null)continue;
    // Heights count from the lowest point of the object.
    const value=level>0?got-checked.origin[1]:got;
    if(Math.abs(value-form[k])>Math.max(10,form[k]*.02))out.push(`Measured by the user: ${a} ${form[k]}${b}, but ${f==='rail'?'railAt':'seatAt'} gives ${value.toFixed(0)} mm (${name}).`);
  }
  return out;
}

// Where the vertical line through x, z crosses the model, from the top down. Metres.
export function crossings(meshes,x,z){
  const out=[];
  for(const m of meshes)for(let i=0;i<m.ind.length;i+=3){
    const [a,b,c]=[m.pos[m.ind[i]],m.pos[m.ind[i+1]],m.pos[m.ind[i+2]]],d=(b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2]);
    if(Math.abs(d)<1e-12)continue;
    const v=((z-a[2])*(c[0]-a[0])-(x-a[0])*(c[2]-a[2]))/d,w=((b[2]-a[2])*(x-a[0])-(b[0]-a[0])*(z-a[2]))/d;
    if(v>=0&&w>=0&&v+w<=1)out.push({y:a[1]+v*(b[1]-a[1])+w*(c[1]-a[1]),up:d>0});
  }
  return out.sort((p,q)=>q.y-p.y);
}
