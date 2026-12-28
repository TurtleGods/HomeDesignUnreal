// Side-by-side refrigerator: body, two doors with a 6 mm gap, long handles, adjustable feet, 912 x 1780 x 716
const steel=material({name:'brushed steel',texture:surface({kind:'brushed',color:[.52,.53,.55]}),metallic:1});
const grey=material({name:'grey body',color:[.2,.2,.21],roughness:.5});
const dark=material({name:'dark plastic',color:[.02,.02,.022],roughness:.6});
for(const x of [-400,400])for(const z of [-300,262])lathe({name:'foot',material:dark,profile:[[0,0],[22,0],[25,3],[25,21],[0,21]],center:[x,0,z]});
const white=material({name:'white liner',color:[.8,.81,.82],roughness:.35});
const glass=material({name:'shelf glass',color:[.75,.85,.85],roughness:.05,opacity:.3});
// The body is hollow, because it is seen when the doors stand open: a back, and a frame of 45 mm walls round two bays.
box({name:'back',material:grey,size:[912,1760,40],center:[0,900,-338],radius:4});
extrude({name:'walls',material:grey,outline:roundedRect(912,1760,4),holes:[-1,1].map(s=>roundedRect(389,1670,12).map(([x,y])=>[x+s*216.5,y])),depth:601,center:[0,900,-18.5]});
for(const s of [-1,1]){
  box({name:'liner',material:white,size:[391,1672,4],center:[s*216.5,900,-317],radius:.5});
  for(const y of [560,840,1120,1400])box({name:'glass shelf',material:glass,size:[391,6,480],center:[s*216.5,y,-78],radius:1});
  for(const y of [170,390])box({name:'drawer',material:white,size:[391,190,480],center:[s*216.5,y,-78],radius:8});
  extrude({name:'seal',material:dark,outline:roundedRect(410,1700,8),holes:[roundedRect(385,1668,12)],depth:8,center:[s*216.5,900,283]});
}
for(const s of [-1,1]){
  // Doors are 60 mm thick with softly rounded edges. Open, each turns with its handle about its outer edge.
  const door=[box({name:'door',material:steel,size:[453,1740,58],center:[s*229.5,905,315],radius:9}),
  box({name:'door liner',material:white,size:[400,1660,6],center:[s*229.5,905,285],radius:2}),
  sweep({name:'handle',material:steel,path:[[s*34,1300,343],[s*34,1300,353],[s*34,600,353],[s*34,600,343]],width:22,thickness:10,radius:3,bend:9})];
  if(state==='open')for(const p of door)p.rotate([0,s*100,0],[s*450,0,316]);
}
// The grille under the doors stands on the front feet.
box({name:'grille',material:dark,size:[900,16,56],center:[0,28,300],radius:2});
box({name:'hinge cover',material:dark,size:[900,14,50],center:[0,1773,300],radius:3});
