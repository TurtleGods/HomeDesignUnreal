// What the user measured beyond a box: the outline of the object seen from above, and sizes that belong to a
// function. form is {shape,corner,main,seatHeight,seatDepth,seatWidth,railHeight}; lengths in millimetres.
// Each is told to the AI and then checked against the model.
export const Shapes={box:'方形',round:'圓形',oval:'橢圓形',l:'L 形',flat:'薄片'};

const side=form=>form.corner==='left'?['-X',-1]:['+X',1];
export const shapeBrief=form=>({
  round:`\nSeen from above its outline is a true circle whose diameter is the width given. Use lathe, or outlines with at least 48 segments, for whatever forms that outline.`,
  oval:`\nSeen from above its outline is an ellipse as wide and as deep as the sizes given.`,
  l:`\nSeen from above it is L-shaped. The main part runs along the back over the whole width and is ${form.main} mm deep from the back. At the ${side(form)[0]} end (${form.corner} as seen from the front) it reaches forward to the full depth; in front of the rest of the main part there is nothing.`,
  flat:`\nIt is a thin, flat thing that stands or hangs upright, facing +Z.`
})[form.shape]??'';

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

export function shapeProblems(form,{meshes,actual}){
  const {shape}=form;if(!shape||shape==='box'||!meshes.length)return [];
  const [W,,D]=actual.map(v=>v/1000),X=W/2,Z=D/2;
  if(shape==='flat')return actual[2]>300?[`It must be thin, but it is ${actual[2].toFixed(0)} mm deep.`]:[];
  if(shape==='round'||shape==='oval'){
    // How far the outline reaches in each direction, against what an ellipse reaches.
    let worst=0,at=0,reach=0,want=0;
    for(let i=0;i<48;i++){
      const a=i*Math.PI/24,c=Math.cos(a),s=Math.sin(a);let far=-1e9;
      for(const m of meshes)for(const p of m.pos)far=Math.max(far,p[0]*c+p[2]*s);
      const ideal=Math.hypot(X*c,Z*s),off=Math.abs(far-ideal)/ideal;
      if(off>worst)[worst,at,reach,want]=[off,i*7.5,far,ideal];
    }
    return worst>.03?[`Seen from above the outline must be ${shape==='round'?'a circle':'an ellipse'}: ${at} degrees from +X towards +Z it reaches ${(reach*1000).toFixed(0)} mm from the centre instead of ${(want*1000).toFixed(0)} mm.`]:[];
  }
  // L: nothing in front of the main part, and something at the front of the corner end.
  const main=form.main/1000,[name,sign]=side(form),front=-Z+main,out=[],solid=(x,z)=>crossings(meshes,x,z).length>0;
  const notch=[.35,.6,.9].flatMap(k=>[.25,.6,.9].map(d=>[-sign*k*X,front+.02+(Z-front-.02)*d]));
  if(notch.some(([x,z])=>solid(x,z)))out.push(`It must be L-shaped: in front of the ${form.main} mm deep main part, on the side away from ${name}, there must be nothing.`);
  if(![.1,.2,.3].some(d=>solid(sign*(X-d*W/2),Z-.06)))out.push(`It must be L-shaped: the ${name} end must reach forward to the full depth.`);
  if(![.1,.2,.3].some(d=>solid(-sign*(X-d*W/2),-Z+main*.6)))out.push('It must be L-shaped: the main part must run along the back over the whole width.');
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
