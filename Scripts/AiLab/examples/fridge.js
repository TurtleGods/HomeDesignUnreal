// Side-by-side refrigerator: body, two doors with a 6 mm gap, long handles, adjustable feet, 912 x 1780 x 716
const steel=material({name:'brushed steel',texture:surface({kind:'brushed',color:[.52,.53,.55]}),metallic:1});
const grey=material({name:'grey body',color:[.2,.2,.21],roughness:.5});
const dark=material({name:'dark plastic',color:[.02,.02,.022],roughness:.6});
for(const x of [-400,400])for(const z of [-300,262])lathe({name:'foot',material:dark,profile:[[0,0],[22,0],[25,3],[25,21],[0,21]],center:[x,0,z]});
box({name:'body',material:grey,size:[912,1760,640],center:[0,900,-38],radius:4});
box({name:'seal',material:dark,size:[880,1730,8],center:[0,905,283],radius:1});
for(const s of [-1,1]){
  // Doors are 60 mm thick with softly rounded edges.
  box({name:'door',material:steel,size:[453,1740,58],center:[s*229.5,905,315],radius:9});
  sweep({name:'handle',material:steel,path:[[s*34,1300,343],[s*34,1300,353],[s*34,600,353],[s*34,600,343]],width:22,thickness:10,radius:3,bend:9});
}
// The grille under the doors stands on the front feet.
box({name:'grille',material:dark,size:[900,16,56],center:[0,28,300],radius:2});
box({name:'hinge cover',material:dark,size:[900,14,50],center:[0,1773,300],radius:3});
