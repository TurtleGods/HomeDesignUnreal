// Ready-made surfaces, worked out from the fabric, veneer, corduroy and fleece builders in ../AssetBuilders.
// They run here at full speed instead of inside the interpreter; a script only names one and sets its numbers.
const {PI,sin,cos,abs,sqrt,floor,min,max,round}=Math,tau=2*PI,N=1024;
const clamp=(v,a,b)=>max(a,min(b,v)),fract=v=>v-floor(v),smooth=(a,b,v)=>{const t=clamp((v-a)/(b-a),0,1);return t*t*(3-2*t);};
const hash=(x,y,s)=>{let h=Math.imul(x+1,374761393)^Math.imul(y+1,668265263)^Math.imul(s+1,1274126177);h=Math.imul(h^h>>>13,1274126177);return ((h^h>>>16)>>>0)/4294967295;};

// Repeating noise: fu and fv are whole numbers of cells across the tile.
function noise(u,v,fu,fv,seed){
  const x=fract(u)*fu,y=fract(v)*fv,i=floor(x),j=floor(y),a=x-i,b=y-j,s=a*a*(3-2*a),t=b*b*(3-2*b),k=(i+1)%fu,l=(j+1)%fv;
  return (hash(i%fu,j%fv,seed)*(1-s)+hash(k,j%fv,seed)*s)*(1-t)+(hash(i%fu,l,seed)*(1-s)+hash(k,l,seed)*s)*t;
}
function fbm(u,v,fu,fv,octaves,seed){let s=0,a=.5,w=0;for(let k=0;k<octaves;k++){s+=a*noise(u,v,fu*2**k,fv*2**k,seed+k);w+=a;a/=2;}return s/w;}
// Distances to the nearest and second nearest of one scattered point per cell.
function cells(u,v,f,seed){
  const x=fract(u)*f,y=fract(v)*f,i=floor(x),j=floor(y);let a=9,b=9,id=0;
  for(let q=-1;q<2;q++)for(let p=-1;p<2;p++){
    const m=(i+p+f)%f,n=(j+q+f)%f,d=Math.hypot(i+p+.15+.7*hash(m,n,seed)-x,j+q+.15+.7*hash(m,n,seed+1)-y);
    if(d<a){b=a;a=d;id=hash(m,n,seed+2);}else if(d<b)b=d;
  }
  return [a,b,id];
}

// Each kind gives its tile size in mm and a function of u, v returning [brightness, height mm, roughness, mix towards the second colour].
const Kinds={
  // scale: thread spacing in mm.
  weave({scale=1.2,relief=.25,variation=.5}){
    const n=160,s=clamp(scale,.5,8);
    return {size:n*s,at(u,v){
      const slub=noise(u,v,40,40,3)-.5,a=u*n+.45*(noise(u,v,12,48,1)-.5)+.2*slub,b=v*n+.45*(noise(u,v,48,12,2)-.5)+.2*slub;
      const over=.5+.5*cos(PI*a)*cos(PI*b),warp=abs(cos(PI*a)),weft=abs(cos(PI*b)),h=over*(.45+.55*warp**.7)*(.75+.25*weft)+(1-over)*(.45+.55*weft**.7)*(.75+.25*warp);
      const thread=over>.5?hash(((round(a)%n)+n)%n,floor(v*9),5):hash(((round(b)%n)+n)%n,floor(u*9),6),fuzz=noise(u,v,512,512,7)-.5;
      return [.62+.5*h+variation*(.34*(thread-.5)+.22*(fbm(u,v,3,3,3,8)-.5))+.12*fuzz,relief*(h+.18*fuzz),.95-.08*h,variation*smooth(.55,.95,thread)];
    }};
  },
  // scale: distance between ribs in mm. The ribs run along u.
  corduroy({scale=3.75,relief=.9}){
    const n=48,s=clamp(scale,1.5,15);
    return {size:n*s,at(u,v){
      const y=v*n+.09*sin(tau*3*u)+.14*(noise(u,v,8,16,2)-.5),rib=max(0,cos(PI*(fract(y)-.5)))**.8,pile=.6*noise(u,v,256,512,3)+.4*noise(u,v,128,256,4);
      return [(.5+.5*rib**.9)*(.86+.28*pile),relief*(rib+.09*(pile-.5)*rib),.95-.08*rib,0];
    }};
  },
  // scale: size of a loop or tuft in mm. For boucle, teddy, sherpa and wool.
  fleece({scale=5,relief=1.6}){
    const f=40,s=clamp(scale,1.5,20);
    return {size:f*s,at(u,v){
      const w=.012*(noise(u,v,24,24,1)-.5),[a,b,id]=cells(u+w,v-w,f,2),[c]=cells(u-w,v+w,f*2,7),curl=noise(u,v,320,320,5)-.5;
      const h=.68*sqrt(max(0,1-min(1,a*1.15)**2))+.24*max(0,1-c)+.2*curl;
      return [.56+.5*h+.14*(id-.5)+.1*smooth(0,.35,b-a),relief*h,.97,id*.5];
    }};
  },
  // scale: size of a pebble in mm.
  leather({scale=1.6,relief=.12,variation=.5}){
    const f=90,s=clamp(scale,.5,6);
    return {size:f*s,at(u,v){
      const w=.006*(noise(u,v,40,40,1)-.5),[a,b,id]=cells(u+w,v-w,f,2),groove=smooth(0,.3,b-a),cloud=fbm(u,v,3,3,4,5)-.5,pore=noise(u,v,400,400,6);
      return [.86+.16*groove+variation*(.35*cloud+.05*(id-.5)),relief*(groove*(.8+.2*(1-a))+.1*pore),.56-.1*groove+.12*(pore-.5)+.1*cloud,0];
    }};
  },
  // Grain runs along u. scale: spacing of the growth lines in mm. variation 0 is straight, 1 strongly figured.
  wood({scale=14,relief=.05,variation=.4}){
    const size=720,rings=clamp(round(size/clamp(scale,3,80)),9,240);
    return {size,at(u,v){
      const bend=variation*(3.2*(fbm(u,v,1,3,2,1)-.5)+.9*(noise(u,v,2,7,2)-.5)),t=v*rings+bend*rings/14+.35*(noise(u,v,3,rings,9)-.5);
      // Each year darkens slowly and ends at a sharp line.
      const line=fract(t),late=line**3*(1-smooth(.94,1,line)),year=hash(((floor(t)%rings)+rings)%rings,0,3);
      const fibre=noise(u,v,5,360,4)-.5,fine=noise(u,v,20,720,5)-.5,pore=smooth(.8,.95,noise(u,v,90,720,6))*(.4+.6*(1-late)),cloud=fbm(u,v,2,3,3,7)-.5;
      return [1-.2*late*(.5+year)+.1*fibre+.07*fine+.12*cloud-.13*pore,relief*(.5*late-pore),.5-.05*late+.1*pore+.05*fine,.6*late*(.4+year)];
    }};
  },
  // scale: distance between veins in mm. variation: how strong they are.
  stone({scale=260,relief=0,variation=.5}){
    const size=1200,f=clamp(round(size/clamp(scale,60,1200)),1,20);
    return {size,at(u,v){
      // Veins are the thin lines where a warped noise crosses its middle; they fade in and out along their length.
      const p=u+.16*(fbm(u,v,f,f,3,1)-.5),q=v+.16*(fbm(u,v,f,f,3,5)-.5),ridge=1-abs(2*noise(p,q,f,f,9)-1),fine=1-abs(2*noise(q,p,f*3,f*3,14)-1);
      const vein=smooth(.93,1,ridge)**1.5*smooth(.25,.7,noise(p,q,f*2,f*2,17))+.4*smooth(.94,1,fine)*smooth(.4,.8,noise(p,q,f*2,f*2,18)),cloud=fbm(p,q,f,f,3,20)-.5,grit=noise(u,v,512,512,25)-.5;
      return [1+.1*cloud+.03*grit,relief*grit,.32+.06*cloud,clamp(variation*(1.7*vein+.5*smooth(.1,.5,cloud)),0,1)];
    }};
  },
  // Brushed metal; the strokes run along u. Give the material metallic 1.
  brushed({scale=.4,relief=.008}){
    const size=clamp(scale,.1,3)*400;
    return {size,at(u,v){const a=.6*noise(u,v,5,1024,1)+.4*noise(u,v,17,512,2)-.5;return [1+.1*a,relief*a,.34+.2*a,0];}};
  }
};
export const SurfaceKinds=Object.keys(Kinds);

export function makeSurface({kind,color,second,...numbers}){
  const {size,at}=Kinds[kind](numbers),rgb=new Float32Array(N*N*3),height=new Float32Array(N*N),rough=new Float32Array(N*N);let mean=0;
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const o=y*N+x,[l,h,r,m]=at((x+.5)/N,(y+.5)/N);
    height[o]=h;rough[o]=clamp(r,.03,1);mean+=l;
    for(let j=0;j<3;j++)rgb[o*3+j]=(color[j]+(second[j]-color[j])*clamp(m,0,1))*max(0,l);
  }
  // The shading of threads and grain must not change the average brightness that was asked for.
  mean/=N*N;for(let i=0;i<rgb.length;i++)rgb[i]=min(1,rgb[i]/mean);
  return {size,n:N,linear:rgb,height,rough};
}
