// Build a self-contained glTF 2.0 frame. Usage: node Scripts/build_poster.cjs artwork.png
const fs = require('node:fs'), path = require('node:path'), crypto = require('node:crypto');
const art = fs.readFileSync(process.argv[2]);
if (art.toString('ascii',1,4)!=='PNG') throw Error('Expected PNG artwork');
const root=path.join(__dirname,'../Saved'), dir=path.join(root,'Posters/white-dog');
const wood=fs.readFileSync(path.join(root,'Materials/warm-living/natural_oak_Color.png'));
fs.mkdirSync(path.join(dir,'models'),{recursive:true});
const g={asset:{version:'2.0',generator:'Homeform'},scene:0,scenes:[{nodes:[0]}],nodes:[{mesh:0}],
 meshes:[{primitives:[]}],accessors:[],bufferViews:[],buffers:[],materials:[],textures:[],images:[]};
const chunks=[];
let length=0;
function view(b){
 const pad=Buffer.alloc((4-b.length%4)%4);
 const i=g.bufferViews.push({buffer:0,byteOffset:length,byteLength:b.length})-1;
 chunks.push(b,pad); length+=b.length+pad.length;return i;
}
function attr(values,n){
 const bytes=Buffer.alloc(values.length*4);
 values.forEach((v,i)=>bytes.writeFloatLE(v,i*4));
 const lists=Array.from({length:n},(_,j)=>values.filter((v,i)=>i%n===j));
 return g.accessors.push({bufferView:view(bytes),componentType:5126,count:values.length/n,type:'VEC'+n,
 min:lists.map(a=>Math.min(...a)),max:lists.map(a=>Math.max(...a))})-1;
}
for(const [i,b] of [art,wood].entries()){
 g.images.push({bufferView:view(b),mimeType:'image/png'});g.textures.push({source:i});
 g.materials.push({name:i?'Natural oak':'White dog print',pbrMetallicRoughness:{baseColorTexture:{index:i},metallicFactor:0,roughnessFactor:i ? .55 : .92}});
}
let p=[],normal=[],uv=[];
function quad(a,b,c,d,st=[[0,1],[1,1],[1,0],[0,0]]){
 const [x,y,z]=b.map((v,i)=>v-a[i]),[l,m,n]=c.map((v,i)=>v-a[i]);
 const cross=[y*n-z*m,z*l-x*n,x*m-y*l],len=Math.hypot(...cross);
 for(const i of [0,1,2,0,2,3]){p.push(...[a,b,c,d][i]);normal.push(...cross.map(t=>t/len));uv.push(...st[i]);}
}
function finish(material){
 g.meshes[0].primitives.push({attributes:{POSITION:attr(p,3),NORMAL:attr(normal,3),TEXCOORD_0:attr(uv,2)},material,mode:4});
 p=[];normal=[];uv=[];
}
const W=.345,H=.4349,F=.015,D=.022, w=W/2, h=H+2*F;
const ring=(b,z)=>[[-w-b,F-b,z],[w+b,F-b,z],[w+b,h-F+b,z],[-w-b,h-F+b,z]];
const inner=ring(0,.006),outer=ring(F,D/2),lip=ring(.0015,D/2),bevel=ring(0,.0095),back=ring(F,-D/2);
quad(...inner);finish(0);
// Four mitred oak rails with a sloping inside bevel and recessed print.
for(let i=0;i<4;i++){
 const j=(i+1)%4, s=i*.21, t=i%2?.78:.64;
 const st=[[s,0],[s,t],[s+.035,t],[s+.035,0]];
 quad(outer[i],outer[j],lip[j],lip[i],st);
 quad(lip[i],lip[j],bevel[j],bevel[i],st);
 quad(bevel[i],bevel[j],inner[j],inner[i],st);
 quad(back[i],back[j],outer[j],outer[i],st);
}
quad(...back.slice().reverse());finish(1);
g.buffers.push({byteLength:length});
const json=Buffer.from(JSON.stringify(g)),js=Buffer.concat([json,Buffer.alloc((4-json.length%4)%4,32)]);
function header(...a){const b=Buffer.alloc(4*a.length);a.forEach((v,i)=>b.writeUInt32LE(v,4*i));return b}
const glb=Buffer.concat([header(0x46546c67,2,28+js.length+length,js.length,0x4e4f534a),js,header(length,0x004e4942),...chunks]);
const file='models/white-dog.glb';
fs.writeFileSync(path.join(dir,file),glb);
fs.writeFileSync(path.join(dir,'catalog.json'),JSON.stringify({format:'homeform-model-pack-v1',id:'homeform-art',version:'1.0.0',name:'Homeform · 白狗木框畫',models:[
 {id:'white-dog',name:'白狗木框畫 · 畫芯 34.5 × 43.49 cm',file,dimensions_m:[.375,.4649,D],
 sha256:crypto.createHash('sha256').update(glb).digest('hex'),properties:{type:'object',can_sit:false,default_elevation_m:1.35}}]},null,2));
