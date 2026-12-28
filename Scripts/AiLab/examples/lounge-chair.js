// Bentwood lounge chair: two moulded plywood shells on laminated legs that curve up into rails, 590 x 740 x 570
const oak=material({name:'natural oak',texture:surface({kind:'wood',color:[.6,.45,.3],second:[.38,.25,.14],scale:7}),roughness:.42});
const dark=material({name:'graphite fixing',color:[.055,.05,.046],roughness:.38,metallic:.5});
const oval=(u,v,k)=>{const a=2*u-1,b=2*v-1;return [a*Math.sqrt(1-k*b*b),b*Math.sqrt(1-k*a*a)];};
// The seat is a saddle with a rolled front; the back is hollowed to hold the sitter.
sheet({name:'seat',material:oak,thickness:10,steps:[56,48],point:(u,v)=>{const [x,y]=oval(u,v,.35);return [294*x,375+33*x*x-17*y*y+5*y,55-230*y];}});
sheet({name:'back',material:oak,thickness:10,steps:[56,48],point:(u,v)=>{const [x,y]=oval(u,v,.42);return [277*x,570+168.5*y,-222-51*y+64*x*x];}});
seatAt({kind:'chair',height:380,back:-170,front:280,width:560});
// Centre lines are cubic curves drawn in the side view, from the foot upwards.
const curve=(parts,n=12)=>parts.flatMap(([a,b,c,d],k)=>Array.from({length:k<parts.length-1?n:n+1},(_,i)=>{const v=i/n,u=1-v;return a.map((x,j)=>x*u*u*u+3*b[j]*v*u*u+3*c[j]*u*v*v+d[j]*v*v*v);}));
const front=curve([[[241,0,205],[224,108,188],[205,222,170],[190,316,155]],[[190,316,155],[185,350,150],[181,373,130],[178,373,90]],[[178,373,90],[172,373,20],[159,375,-90],[155,367,-132]],[[155,367,-132],[152,359,-148],[152,318,-149],[152,265,-170]]]);
const rear=curve([[[175,0,-270],[167,117,-232],[154,260,-172],[152,332,-170]],[[152,332,-170],[150,411,-168],[151,469,-194],[152,544,-215]]]);
// 48 mm wide strips, 19 mm thick, lying across the chair.
for(const [name,path] of [['front leg and rail',front],['rear leg and back support',rear]])
  sweep({name,material:oak,path,width:48,thickness:19,radius:5,wide:[1,0,0],level:true}).mirror('x');
for(const s of [-1,1])for(const [y,z] of [[283,-154],[321,-144]])lathe({name:'fixing',material:dark,profile:[[0,-3],[4,-3],[5,-2],[5,16],[0,16]]}).rotate([0,0,-s*90]).translate([s*160,y,z]);
