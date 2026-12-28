// Two-door cabinet: carcass boards, recessed plinth, overlay doors with 3 mm gaps, bar handles, 800 x 760 x 400
const white=material({name:'white lacquer',color:[.82,.82,.8],roughness:.35});
const oak=material({name:'oak top',texture:surface({kind:'wood',color:[.55,.38,.22],second:[.3,.18,.09],scale:10}),roughness:.45});
const steel=material({name:'brushed steel',texture:surface({kind:'brushed',color:[.6,.6,.62]}),metallic:1});
box({name:'plinth',material:white,size:[760,61,320],center:[0,30.5,-30],radius:1});
box({name:'bottom',material:white,size:[800,18,355],center:[0,69,-22.5],radius:1});
for(const s of [-1,1])box({name:'side',material:white,size:[18,664,355],center:[s*391,409,-22.5],radius:1});
box({name:'back',material:white,size:[766,664,6],center:[0,409,-197],radius:.5});
box({name:'shelf',material:white,size:[764,18,330],center:[0,409,-30],radius:1});
// The top overhangs the doors by 2 mm; its grain runs along the width.
box({name:'top',material:oak,size:[800,20,375],center:[0,750,-12.5],radius:2}).grain('x');
supportAt({kind:'cabinet',heights:[760]});
// Doors stand 18 mm proud of the carcass, 2 mm clear all round and 3 mm apart.
// When open, each door and its handle turn together about the outer edge, towards the front.
const turn=state==='open'?100:0;
for(const s of [-1,1]){
  const parts=[box({name:'door',material:white,size:[396.5,658,18],center:[s*199.75,409,164],radius:1.5}),
  tube({name:'handle',material:steel,path:[[s*32,470,172],[s*32,470,195],[s*32,350,195],[s*32,350,172]],radius:5,bend:7})];
  for(const p of parts)p.rotate([0,s*turn,0],[s*398,0,173]);
}
