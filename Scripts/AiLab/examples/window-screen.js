// Sliding insect screen: aluminium frame with tracks, one fixed post and a mesh sash that slides left or right, 1200 x 1500 x 50
const metal=material({name:'white aluminium',color:[.75,.76,.76],roughness:.4,metallic:.2});
const net=material({name:'grey mesh',color:[.12,.13,.13],roughness:.8,opacity:.35});
const black=material({name:'black pull',color:[.02,.02,.02],roughness:.6});
// The outer frame stays where it is. Its head and sill carry the tracks.
extrude({name:'frame',material:metal,outline:roundedRect(1200,1500,2),holes:[roundedRect(1140,1440,2)],depth:50,bevel:1,center:[0,750,0]});
for(const y of [33,1467])box({name:'track',material:metal,size:[1142,8,6],center:[0,y,8],radius:.5});
// The sash covers the middle half of the opening and runs on the track to either end of it.
const slide=({left:-1,right:1}[state]??0)*283;
extrude({name:'sash',material:metal,outline:roundedRect(570,1434,2),holes:[roundedRect(514,1378,2)],depth:18,bevel:1,center:[slide,750,8]});
box({name:'mesh',material:net,size:[518,1382,1],center:[slide,750,8],radius:.1});
for(const s of [-1,1])box({name:'pull',material:black,size:[14,120,6],center:[slide+s*271,750,19],radius:2});
