// The opened state of a side-by-side fridge: a hollow cabinet with a generic
// interior, and helpers to swing the door parts about their hinges and to
// describe the result as a variant of the closed model.
// The interior is not taken from any product: freezer on the left, fridge on
// the right, glass shelves, bottom drawers, door bins and a ceiling lamp.
import {roundedBox} from './rounded_box.mjs';

const srgb=rgb=>rgb.map(v=>((v/255+.055)/1.055)**2.4);
// Appended after the closed model's own materials; `first` is the index of the first one.
export const interiorMaterials=[
 {name:'Liner white',pbrMetallicRoughness:{baseColorFactor:[...srgb([236,238,238]),1],roughnessFactor:.42,metallicFactor:0}},
 {name:'Shelf glass',pbrMetallicRoughness:{baseColorFactor:[...srgb([198,218,220]),1],roughnessFactor:.08,metallicFactor:0}},
 {name:'Frosted drawer',pbrMetallicRoughness:{baseColorFactor:[...srgb([222,228,232]),1],roughnessFactor:.3,metallicFactor:0}},
 {name:'Shelf trim',pbrMetallicRoughness:{baseColorFactor:[...srgb([186,189,192]),1],roughnessFactor:.3,metallicFactor:.6}},
 {name:'Interior lamp',pbrMetallicRoughness:{baseColorFactor:[1,1,1,1],roughnessFactor:.5,metallicFactor:0},emissiveFactor:[1,.96,.9],
  extensions:{KHR_materials_emissive_strength:{emissiveStrength:6}}}
];

// All sizes in mm, front +Z. c: {x0,x1,y0,y1,z0,z1} outer cabinet; divider: x of the partition centre.
export function hollowCabinet(meshes,c,divider,shell,first,wall=45){
 const box=(name,x0,x1,y0,y1,z0,z1,mat,r=1)=>roundedBox(meshes,name,[x1-x0,y1-y0,z1-z0].map(v=>v/1000),
  [(x0+x1)/2,(y0+y1)/2,(z0+z1)/2].map(v=>v/1000),mat,r/1000);
 const L=first,GLASS=first+1,DRAWER=first+2,TRIM=first+3,LAMP=first+4;
 const floor=c.y0+60,top=c.y1-wall,back=c.z0+wall;
 box('Left wall',c.x0,c.x0+wall,c.y0,c.y1,c.z0,c.z1,shell,4);
 box('Right wall',c.x1-wall,c.x1,c.y0,c.y1,c.z0,c.z1,shell,4);
 box('Top wall',c.x0+wall,c.x1-wall,top,c.y1,c.z0,c.z1,shell);
 box('Bottom wall',c.x0+wall,c.x1-wall,c.y0,floor,c.z0,c.z1,shell);
 box('Back wall',c.x0+wall,c.x1-wall,floor,top,c.z0,back,shell);
 box('Partition',divider-20,divider+20,floor,top,back,c.z1,L,2);
 for(const [name,x0,x1,shelves] of [['Freezer',c.x0+wall,divider-20,[430,740,1050,1360]],['Fridge',divider+20,c.x1-wall,[530,880,1230]]]){
  // The liner covers every inside face of the compartment.
  box(name+' liner back',x0,x1,floor,top,back,back+4,L);
  box(name+' liner left',x0,x0+4,floor,top,back+4,c.z1,L);
  box(name+' liner right',x1-4,x1,floor,top,back+4,c.z1,L);
  box(name+' liner top',x0+4,x1-4,top-4,top,back+4,c.z1,L);
  box(name+' liner floor',x0+4,x1-4,floor,floor+4,back+4,c.z1,L);
  const front=c.z1-150;
  for(const [i,y] of shelves.entries()){
   const h=c.y0+y;
   box(name+' shelf '+i,x0+6,x1-6,h,h+6,back+6,front,GLASS);
   box(name+' shelf edge '+i,x0+6,x1-6,h-3,h+9,front,front+10,TRIM,2);
   for(const x of [x0+4,x1-10])box(name+' shelf rail '+i+' '+x,x,x+6,h-8,h,back+6,front,L);
  }
  // Two stacked drawers under the lowest shelf.
  const low=floor+10,high=c.y0+shelves[0]-14,each=(high-low-8)/2;
  for(let i=0;i<2;i++){
   const y0=low+i*(each+8),y1=y0+each;
   box(name+' drawer '+i,x0+10,x1-10,y0,y1,back+30,front-4,DRAWER,6);
   box(name+' drawer front '+i,x0+8,x1-8,y0,y1,front-4,front+8,DRAWER,4);
   box(name+' drawer pull '+i,x0+60,x1-60,y1-22,y1-10,front+8,front+20,TRIM,3);
  }
  box(name+' lamp',(x0+x1)/2-90,(x0+x1)/2+90,top-10,top-4,back+120,back+260,LAMP,2);
 }
}

// The inside of one door, built in the closed position: gasket, raised liner and four bins.
// x0..x1 is the door, z is the plane its back face closes against, which the liner passes through.
export function doorInside(meshes,side,x0,x1,y0,y1,z,gasket,first){
 const box=(name,ax,bx,ay,by,az,bz,mat,r=1)=>roundedBox(meshes,side+' '+name,[bx-ax,by-ay,bz-az].map(v=>v/1000),
  [(ax+bx)/2,(ay+by)/2,(az+bz)/2].map(v=>v/1000),mat,r/1000);
 const L=first,DRAWER=first+2;
 box('gasket',x0+6,x1-6,y0+6,y1-6,z-17,z,gasket,2);
 const a=x0+46,b=x1-46;
 box('door liner',a,b,y0+40,y1-40,z-34,z-17,L,4);
 for(const x of [a,b-12])box('bin post '+x,x,x+12,y0+60,y1-60,z-120,z-34,L,3);
 const span=y1-y0-240;
 for(let i=0;i<4;i++){
  const y=y0+90+i*span/3;
  box('bin floor '+i,a+12,b-12,y,y+5,z-124,z-34,DRAWER);
  box('bin front '+i,a+12,b-12,y,y+70,z-128,z-124,DRAWER,2);
 }
}

// Swings every mesh from index `from` about the vertical axis through pivot (m), by degrees.
// A positive angle carries +X towards +Z, which opens a door hinged on its left edge.
export function swing(meshes,from,pivot,degrees){
 const t=degrees*Math.PI/180,c=Math.cos(t),s=Math.sin(t);
 for(const m of meshes.slice(from)){
  for(const p of m.pos){const x=p[0]-pivot[0],z=p[2]-pivot[1];p[0]=pivot[0]+x*c-z*s;p[2]=pivot[1]+x*s+z*c;}
  for(const n of m.norm){const x=n[0],z=n[2];n[0]=x*c-z*s;n[2]=x*s+z*c;}
 }
}
