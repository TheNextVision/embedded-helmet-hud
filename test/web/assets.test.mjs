import {test} from 'node:test';import assert from 'node:assert/strict';import fs from 'node:fs';import path from 'node:path';import zlib from 'node:zlib';
test('mobile package has image sequence and masks, no 3D libraries, stays below 1 MiB',()=>{
 const manifest=JSON.parse(fs.readFileSync('web-manifest.json','utf8'));
 assert.ok(manifest.reduce((n,x)=>n+x.gzip,0)<1024*1024);
 assert.ok(!manifest.some(x=>/vendor|\.glb$/.test(x.path)));
 const {frames}=JSON.parse(fs.readFileSync('web/assets/images.json','utf8'));
 assert.ok(frames>=21);
 assert.ok(manifest.some(x=>x.path==='/apple-touch-icon.png'));
 const icon=fs.readFileSync('web/apple-touch-icon.png');assert.deepEqual([...icon.subarray(0,4)],[0x89,0x50,0x4e,0x47]);
 for(let i=0;i<frames;i++)for(const type of ['helmet','eyes']){
  const p=`/assets/${type}-${i}.webp`;assert.ok(manifest.some(x=>x.path===p));
  const b=fs.readFileSync('web'+p);assert.equal(b.toString('ascii',0,4),'RIFF');assert.equal(b.toString('ascii',8,12),'WEBP');
 }
 for(const x of manifest){
  const raw=fs.readFileSync('web'+x.path);assert.deepEqual(zlib.gunzipSync(fs.readFileSync('data'+x.path+'.gz')),raw);
  if(x.path.endsWith('.js'))for(const m of raw.toString().matchAll(/^\s*import[\s\S]*?\bfrom\s*['"]([^'"]+)['"]/gm)){
   assert.ok(m[1].startsWith('.'));assert.ok(fs.existsSync(path.join('web',path.dirname(x.path),m[1])));
  }
 }
});
