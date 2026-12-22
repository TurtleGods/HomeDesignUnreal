// Builds the wood material pack: the ten Poly Haven finishes of wood 1.0.0, the
// Walnut C-0 veneer and the generated natural oak (build_warm_surfaces.mjs).
// The Poly Haven maps are not in the repository: download the wood ZIP from its
// GitHub release (materials-wood-v*) and pass its path.
// Writes the ZIP and its .sha256 to Saved/Release; material ZIPs are release
// attachments and are not kept in the repository.
//   node Scripts/AssetBuilders/build_wood_pack.mjs <Homeform-wood-x.y.z.zip>
import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {inflateRawSync} from 'node:zlib';
import {zip,png} from './furniture_assets.mjs';

const root=new URL('../../',import.meta.url);
// The ten Poly Haven finishes come from a published wood ZIP of any version.
assert(process.argv[2],'usage: node build_wood_pack.mjs <Homeform-wood-x.y.z.zip>');
const source=fs.readFileSync(process.argv[2]),entries=new Map();
const end=source.lastIndexOf(Buffer.from([0x50,0x4b,5,6]));
assert(end>=0,'not a ZIP');
for(let at=source.readUInt32LE(end+16),n=source.readUInt16LE(end+10);n--;){
 assert.equal(source.readUInt32LE(at),0x02014b50);
 const method=source.readUInt16LE(at+10),size=source.readUInt32LE(at+20),length=source.readUInt16LE(at+28);
 const local=source.readUInt32LE(at+42),start=local+30+source.readUInt16LE(local+26)+source.readUInt16LE(local+28);
 const raw=source.subarray(start,start+size);
 entries.set(source.toString('utf8',at+46,at+46+length),method?inflateRawSync(raw):raw);
 at+=46+length+source.readUInt16LE(at+30)+source.readUInt16LE(at+32);
}
const read=name=>entries.get(name);
const hash=data=>createHash('sha256').update(data).digest('hex');
const pack=JSON.parse(read('catalog.json').toString('utf8').replace(/^\uFEFF/,''));
// Everything this script adds itself is rebuilt from the repository.
const own=['natural-oak'];
pack.Materials=pack.Materials.filter(m=>m.Id!=='walnut-c0'&&!own.includes(m.Id));
assert.equal(pack.Materials.length,10);
const notice=read('LICENSE.txt').toString('utf8'),mark='Original ten materials:\n';
const license=Buffer.from(notice.includes(mark)?notice.slice(notice.indexOf(mark)+mark.length):notice);const files=new Map();
for(const m of pack.Materials)for(const [name,digest] of Object.entries(m.Sha256)){
 const data=read(name);
 assert.equal(hash(data),digest);
 files.set(name,data);
}
const color=fs.readFileSync(new URL('SourceAssets/pending/lounge/source/walnut-c0.png',root));
assert(fs.readFileSync(new URL('SourceAssets/model-packs/lounge/models/walnut-tripod-table-67.glb',root)).includes(color));
// Only the inner veneer UVs (227,179)..(773,725) of the 1000px card belong to the table.
const veneer=fs.readFileSync(new URL('SourceAssets/material-packs/wood/walnut-c0_Color.png',root));
assert.equal(veneer.readUInt32BE(16),546);
assert.equal(veneer.readUInt32BE(20),546);
const m={Id:'walnut-c0',Name:'木作 · 胡桃木 C-0',DefaultSize:.546/.81,NormalDepth:0,
 RoughnessScale:1,MirrorRepeat:true,SampleRegion:[0,0,1,1],Sha256:{},Source:'Homeform user-supplied Walnut C-0 swatch'};
const rough=Math.round(.39*255);
for(const [kind,data] of Object.entries({Color:veneer,Normal:png(4,4,Buffer.alloc(48,Buffer.from([128,128,255]))),Roughness:png(4,4,Buffer.alloc(48,rough))})){
 const name=m[kind]='walnut-c0_'+kind+'.png';
 files.set(name,data);
 m.Sha256[name]=hash(data);
}
pack.Materials.push(m);
// Materials added since: one folder each, holding material.json and its maps.
const added=[];
for(const id of own){
 const dir=new URL('SourceAssets/material-packs/wood/'+id+'/',root);
 const entry=JSON.parse(fs.readFileSync(new URL('material.json',dir)));
 for(const [name,digest] of Object.entries(entry.Sha256)){
  const data=fs.readFileSync(new URL(name,dir));
  assert.equal(hash(data),digest);
  files.set(name,data);
 }
 pack.Materials.push(entry);
 added.push(entry.Name);
}
pack.Version='1.2.0';
pack.Name='木作';
const catalog=Buffer.from(JSON.stringify(pack,null,2)+'\n');
files.set('catalog.json',catalog);
files.set('LICENSE.txt',Buffer.concat([Buffer.from('Added in 1.2.0, not covered by the notice below: '+added.join(', ')+'.\n'),Buffer.from('Walnut C-0 is a user-provided sample, excluded from the CC0 notice below.\nOriginal ten materials:\n'),license]));
const archive=zip([...files]),name='Homeform-wood-'+pack.Version+'.zip';
fs.writeFileSync(new URL('SourceAssets/material-packs/wood/catalog.json',root),catalog);
const out=new URL('Saved/Release/',root);
fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(new URL(name,out),archive);
fs.writeFileSync(new URL(name+'.sha256',out),hash(archive)+'  '+name+'\n');
console.log(name,archive.length,pack.Materials.length);
