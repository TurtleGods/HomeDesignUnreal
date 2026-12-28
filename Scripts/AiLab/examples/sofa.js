// Sofa with loose seat and back cushions, wide arms and hidden feet, 2280 x 830 x 950
const cloth=material({name:'charcoal weave',texture:surface({kind:'weave',color:[.045,.047,.05],second:[.1,.1,.11],scale:1.1})});
const black=material({name:'black feet',color:[.01,.01,.011],roughness:.8});
// Short feet set back under the frame.
for(const x of [-1020,1020])for(const z of [-385,390])box({name:'foot',material:black,size:[76,20,70],center:[x,10,z],radius:3});
// Frame: an apron under the seats, a back higher than the arms, and two wide arms that give the outside size.
upholstered({name:'apron',material:cloth,size:[1802,267,790],center:[0,152.5,50],axis:'z',corner:13,crown:4,bulge:3,piping:1});
upholstered({name:'back frame',material:cloth,size:[1804,686,145],center:[0,362,-402.5],axis:'z',corner:17,crown:5,bulge:4,piping:1});
for(const s of [-1,1])upholstered({name:'arm',material:cloth,size:[240,532,950],center:[s*1020,285,0],axis:'x',corner:18,crown:5,bulge:4,piping:1});
// Two seat cushions meet at a narrow joint. The seat is 450 mm high and 600 mm deep.
for(const s of [-1,1])upholstered({name:'seat cushion',material:cloth,size:[898,168,600],center:[s*450.5,366,159],axis:'y',corner:23,crown:18,bulge:9,piping:1.3,wrinkle:5});
seatAt({kind:'sofa',height:450,back:-141,front:459,width:1800});
// Thick back cushions sink behind the seats and lean back 13 degrees.
for(const s of [-1,1])upholstered({name:'back cushion',material:cloth,size:[898,460,270],center:[s*450.5,600,-225],axis:'z',corner:32,crown:56,bulge:21,piping:1.3,wrinkle:8}).map(([x,y,z])=>[x,y,z-(y-370)*.23]);
