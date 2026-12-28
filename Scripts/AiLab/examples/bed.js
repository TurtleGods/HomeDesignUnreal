// Platform bed: wooden base on a recessed plinth, headboard, mattress, duvet and two pillows, 1640 x 885 x 1940
const oak=material({name:'oak',texture:surface({kind:'wood',color:[.5,.34,.2],second:[.28,.17,.08],scale:12}),roughness:.5});
const linen=material({name:'white linen',texture:surface({kind:'weave',color:[.78,.77,.73],second:[.6,.58,.52],scale:.8,relief:.15})});
const grey=material({name:'grey duvet',texture:surface({kind:'weave',color:[.3,.32,.33],second:[.2,.21,.22],scale:1.4})});
box({name:'plinth',material:oak,size:[1500,101,1760],center:[0,50.5,20],radius:2}).grain('x');
box({name:'platform',material:oak,size:[1640,180,1900],center:[0,190,20],radius:6}).grain('z');
box({name:'headboard',material:oak,size:[1640,885,40],center:[0,442.5,-950],radius:6}).grain('x');
upholstered({name:'mattress',material:linen,size:[1520,240,1880],center:[0,399,10],axis:'y',corner:70,crown:10,bulge:8,piping:3});
// People sit on the foot end.
seatAt({kind:'bed',height:610,back:480,front:930,width:1480});
// Soft bedding has no piping, a high crown and slack folds.
upholstered({name:'duvet',material:grey,size:[1580,110,1280],center:[0,560,330],axis:'y',corner:90,crown:40,bulge:12,piping:0,wrinkle:16});
for(const s of [-1,1])upholstered({name:'pillow',material:linen,size:[700,160,430],center:[s*380,592,-690],axis:'y',corner:70,crown:70,bulge:10,piping:0,wrinkle:9});
