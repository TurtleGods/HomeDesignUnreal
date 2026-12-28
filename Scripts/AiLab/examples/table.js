// Dining table: rounded top with soft edge, aprons and four splayed tapered legs, 1050 x 720 x 750
const oak=material({name:'warm oak',texture:surface({kind:'wood',color:[.55,.36,.2],second:[.3,.17,.08],scale:9}),roughness:.43});
supportAt({kind:'table',heights:[720]});
const dark=material({name:'dark bolt',color:[.07,.033,.018],roughness:.28,metallic:.75});
// A 21 mm top with a superellipse outline; extrude lies in XY, so it is turned flat.
extrude({name:'top',material:oak,outline:superellipse(1050,750,4),depth:21,bevel:6}).rotate([90,0,0]).translate([0,709.5,0]).grain('x');
for(const s of [-1,1]){
  box({name:'long apron',material:oak,size:[697,57,24],center:[0,671,s*222],radius:1.5}).grain('x');
  box({name:'short apron',material:oak,size:[24,57,411],center:[s*365,671,0],radius:1.5}).grain('z');
  // Legs lean outwards 4 degrees both ways and narrow to three quarters at the floor.
  for(const f of [-1,1]){
    sweep({name:'leg',material:oak,path:[[s*365,700,f*222],[s*417,0,f*269]],width:39,thickness:43,radius:6,taper:[1,.75],level:true});
    lathe({name:'bolt',material:dark,profile:[[0,0],[7,0],[7,2],[6,3],[0,3]]}).rotate([0,0,-s*90]).translate([s*377,671,f*190]);
  }
}
