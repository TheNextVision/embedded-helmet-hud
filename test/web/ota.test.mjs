import {test} from 'node:test';import assert from 'node:assert/strict';import fs from 'node:fs';import path from 'node:path';import os from 'node:os';import {spawnSync} from 'node:child_process';
test('real OTA controller with simulated Arduino/network adapters never writes firmware',()=>{
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'helmet-ota-'));const exe=path.join(dir,process.platform==='win32'?'test.exe':'test');
 try{
  const compile=spawnSync(process.env.CXX||'g++',['-std=c++11','-DARDUINO','-DMASK_BOARD_ESP32S3','-Itest/ota_stubs','-Isrc/mask','test/ota_native.cpp','src/mask/web/ota_control.cpp','-o',exe],{encoding:'utf8'});
  assert.equal(compile.status,0,compile.stderr||String(compile.error));const run=spawnSync(exe,[],{encoding:'utf8'});assert.equal(run.status,0,run.stderr||run.stdout);
 }finally{fs.rmSync(dir,{recursive:true,force:true});}
});
