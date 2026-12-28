// Glass display cabinet: black steel frame, framed glass door, glass sides and shelves, 420 x 1550 x 370
const black=material({name:'matt black steel',color:[.012,.012,.013],roughness:.55,metallic:.3});
const glass=material({name:'clear glass',color:[.7,.8,.78],roughness:.05,opacity:.22});
box({name:'base',material:black,size:[420,80,370],center:[0,40,0],radius:2});
box({name:'top',material:black,size:[420,40,370],center:[0,1530,0],radius:2});
for(const x of [-200,200])for(const z of [-175,150])box({name:'post',material:black,size:[20,1432,20],center:[x,795,z],radius:1.5});
box({name:'back',material:black,size:[382,1432,8],center:[0,795,-181],radius:.5});
for(const s of [-1,1])box({name:'side glass',material:glass,size:[5,1432,306],center:[s*203,795,-12.5],radius:.5});
for(const y of [440,800,1160])box({name:'glass shelf',material:glass,size:[378,6,318],center:[0,y,-14],radius:1});
supportAt({kind:'cabinet',heights:[1550]});
// The door is one frame with a window cut through it, and a pane set in the window.
const door=[extrude({name:'door frame',material:black,outline:roundedRect(418,1430,2),holes:[roundedRect(378,1390,2)],depth:18,bevel:1.5,center:[0,795,169]}),
box({name:'door glass',material:glass,size:[380,1392,5],center:[0,795,169],radius:.5}),
box({name:'handle',material:black,size:[8,120,8],center:[183,795,181],radius:2})];
// Hinged on the left, so it turns the other way from a door hinged on the right.
if(state==='open')for(const p of door)p.rotate([0,-100,0],[-209,0,178]);
