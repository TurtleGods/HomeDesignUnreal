// Dining chair: bent steel tube frame, moulded plywood seat and curved back, 525 x 765 x 500
const oak=material({name:'pale oak veneer',texture:surface({kind:'wood',color:[.62,.46,.3],second:[.36,.22,.11],scale:6}),roughness:.45});
const black=material({name:'black enamel',color:[.01,.01,.011],roughness:.3,metallic:.4});
// Each side is two tubes: front leg into seat rail, and back leg into back post. Tube radius 11.
for(const s of [-1,1]){
  tube({name:'front leg and seat rail',material:black,path:[[s*251.5,0,239],[s*251.5,445,215],[s*251.5,445,-190]],radius:11,bend:45,level:true});
  tube({name:'back leg and post',material:black,path:[[s*251.5,0,-239],[s*251.5,445,-190],[s*240,735,-226]],radius:11,bend:80,level:true});
}
for(const z of [215,-190])tube({name:'cross rail',material:black,path:[[-251.5,445,z],[251.5,445,z]],radius:9});
// A square is mapped to a softly squared oval, so the panels have round corners.
const oval=(u,v,k)=>{const a=2*u-1,b=2*v-1;return [a*Math.sqrt(1-k*b*b),b*Math.sqrt(1-k*a*a)];};
// Seat 10 mm thick, dished 8 mm, with the front edge rolled down.
sheet({name:'seat',material:oak,thickness:10,steps:[40,40],point:(u,v)=>{const [a,b]=oval(u,v,.3);return [228*a,469-8*(1-a*a)*(1-b*b)-14*Math.max(0,b-.6)**2*6,10+212*b];}});
seatAt({kind:'chair',height:466,back:-190,front:215,width:440});
// The back wraps forward at its sides and leans with the posts.
sheet({name:'back',material:oak,thickness:10,steps:[40,24],point:(u,v)=>{const [a,b]=oval(u,v,.4),y=667+98*b;return [243*a,y,-216+26*a*a-.124*(y-569)];}});
