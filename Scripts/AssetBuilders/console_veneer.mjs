import {png} from './furniture_assets.mjs';
// Continuous veneer across the four bays with local grain deflection at knots.
export function veneer([red,green,blue]=[192,134,89]){
 const w=3072,h=512,data=Buffer.alloc(w*h*3);
 let seed=45321;
 const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296-.5);
 const bands=Array.from({length:2048},rand);
 const knots=[[282,202],[1090,312],[1930,141],[2600,235]];
 for(let x=0;x<w;x++)for(let y=0;y<h;y++){
   let t=y+4*Math.sin(x*.007+y*.037)+9*Math.sin(x*.0028+y*.019)+1.3*Math.sin(x*.017+y*.105);
   let stain=0;
   for(const [a,b] of knots){
     const d=((x-a)/67)**2+((y-b)/17)**2;
     if(d<12){t+=(y-b)*1.4*Math.exp(-d*.55);stain+=.37*Math.exp(-d*10);}
   }
   const ring=t*.78+.9*Math.sin(.16*t)+.35*rand();
   const value=1+.055*Math.sin(t*.072)+.04*Math.cos(x*.004+t*.026)
     -.12*(.5+.5*Math.cos(ring))**7+.13*bands[Math.floor(2*t+200)]+.085*rand()-stain;
   const p=(y*w+x)*3;
   data[p]=Math.min(255,red*value);data[p+1]=green*value;data[p+2]=blue*value;
 }
 return png(w,h,data);
}
