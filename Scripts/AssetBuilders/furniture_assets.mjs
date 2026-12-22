import {deflateSync,deflateRawSync} from 'node:zlib';
const crcTable = Array.from({length:256}, (_,i) => {
  for(let j=0;j<8;j++) i=(i&1)?0xedb88320^(i>>>1):i>>>1;
  return i>>>0;
});
function crc32(b) {let c=0xffffffff; for(const v of b)c=crcTable[(c^v)&255]^(c>>>8);return (c^0xffffffff)>>>0;}
function png(w,h,rgb) {
  function chunk(type,data) {
    const t=Buffer.from(type), header=Buffer.alloc(4), tail=Buffer.alloc(4);
    header.writeUInt32BE(data.length); tail.writeUInt32BE(crc32(Buffer.concat([t,data])));
    return Buffer.concat([header,t,data,tail]);
  }
  const header=Buffer.alloc(13);header.writeUInt32BE(w);header.writeUInt32BE(h,4);header[8]=8;header[9]=2;
  const scan=Buffer.alloc(h*(w*3+1));for(let y=0;y<h;y++)rgb.copy(scan,y*(w*3+1)+1,y*w*3,(y+1)*w*3);
  return Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',header),chunk('IDAT',deflateSync(scan,{level:9})),chunk('IEND',Buffer.alloc(0))]);
}

export {png};
export function zip(entries) {
  const local=[],central=[];let offset=0;
  for(const [name,data] of entries) {
    const n=Buffer.from(name),compressed=deflateRawSync(data,{level:9}),crc=crc32(data);
    const h=Buffer.alloc(30);h.writeUInt32LE(0x04034b50);h.writeUInt16LE(20,4);h.writeUInt16LE(0x800,6);h.writeUInt16LE(8,8);h.writeUInt16LE(0x5021,12);
    h.writeUInt32LE(crc,14);h.writeUInt32LE(compressed.length,18);h.writeUInt32LE(data.length,22);h.writeUInt16LE(n.length,26);
    local.push(h,n,compressed);
    const c=Buffer.alloc(46);c.writeUInt32LE(0x02014b50);c.writeUInt16LE(20,4);c.writeUInt16LE(20,6);c.writeUInt16LE(0x800,8);c.writeUInt16LE(8,10);c.writeUInt16LE(0x5021,14);
    c.writeUInt32LE(crc,16);c.writeUInt32LE(compressed.length,20);c.writeUInt32LE(data.length,24);c.writeUInt16LE(n.length,28);c.writeUInt32LE(offset,42);central.push(c,n);
    offset+=h.length+n.length+compressed.length;
  }
  const cd=Buffer.concat(central),end=Buffer.alloc(22);end.writeUInt32LE(0x06054b50);end.writeUInt16LE(entries.length,8);end.writeUInt16LE(entries.length,10);end.writeUInt32LE(cd.length,12);end.writeUInt32LE(offset,16);
  return Buffer.concat([...local,cd,end]);
}

export function encodeGlb(def,meshes,materials,textureBytes,imageNames=[]) {
const gltf={asset:{version:'2.0',generator:'Homeform furniture assets'},scene:0,scenes:[{nodes:[0]}],nodes:[{name:def.name,children:[]}],meshes:[],materials,textures:textureBytes.map((_,source)=>({source,sampler:0})),samplers:textureBytes.length?[{magFilter:9729,minFilter:9987,wrapS:10497,wrapT:10497}]:[],images:[],buffers:[],bufferViews:[],accessors:[],extras:{dimensions_m:def.dimensions_m,origin:'floor center',front:'+Z',accuracy:def.accuracy,homeform_properties:def.properties,reference:def.reference,construction:def.construction}};
if(materials.some(m=>m.extensions?.KHR_materials_emissive_strength))gltf.extensionsUsed=['KHR_materials_emissive_strength'];
const chunks=[];let length=0;
function view(bytes,target) {
  const pad=(4-length%4)%4;if(pad){chunks.push(Buffer.alloc(pad));length+=pad;}
  const id=gltf.bufferViews.length;
  gltf.bufferViews.push({buffer:0,byteOffset:length,byteLength:bytes.length,...(target?{target}:{})});chunks.push(bytes);length+=bytes.length;return id;
}
function acc(values,type) {
  const isIndex=type==='SCALAR',count=isIndex?values.length:values.length,flat=isIndex?values:values.flat();
  const bytes=Buffer.alloc(flat.length*4);flat.forEach((v,i)=>isIndex?bytes.writeUInt32LE(v,i*4):bytes.writeFloatLE(v,i*4));
  const a={bufferView:view(bytes,isIndex?34963:34962),componentType:isIndex?5125:5126,count,type};
  if(type==='VEC3'){a.min=[0,1,2].map(i=>Math.min(...values.map(v=>v[i])));a.max=[0,1,2].map(i=>Math.max(...values.map(v=>v[i])));}
  gltf.accessors.push(a);return gltf.accessors.length-1;
}
for(const m of meshes) {
  const primitive={attributes:{POSITION:acc(m.pos,'VEC3'),NORMAL:acc(m.norm,'VEC3'),TEXCOORD_0:acc(m.uv,'VEC2')},indices:acc(m.ind,'SCALAR'),material:m.material};
  const mesh=gltf.meshes.length;gltf.meshes.push({name:m.name,primitives:[primitive]});
  gltf.nodes[0].children.push(gltf.nodes.length);gltf.nodes.push({name:m.name,mesh});
}
for(const [i,bytes] of textureBytes.entries())gltf.images.push({name:imageNames[i]??(i?'Fabric micro normal':'Fabric woven charcoal'),bufferView:view(bytes),mimeType:'image/png'});
gltf.buffers=[{byteLength:length}];
let json=Buffer.from(JSON.stringify(gltf));json=Buffer.concat([json,Buffer.alloc((4-json.length%4)%4,32)]);
let bin=Buffer.concat(chunks);bin=Buffer.concat([bin,Buffer.alloc((4-bin.length%4)%4)]);
const header=Buffer.alloc(12),jh=Buffer.alloc(8),bh=Buffer.alloc(8);
header.write('glTF');header.writeUInt32LE(2,4);header.writeUInt32LE(28+json.length+bin.length,8);
jh.writeUInt32LE(json.length);jh.write('JSON',4);bh.writeUInt32LE(bin.length);bh.write('BIN\0',4);
return Buffer.concat([header,jh,json,bh,bin]);

}
