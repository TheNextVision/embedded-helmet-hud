import {test} from 'node:test';import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';import fs from 'node:fs';import path from 'node:path';import os from 'node:os';
import {duties} from '../../web/state.js';
test('actual C++ PWM matches one-shot browser sequence across millis rollover; OTA policy expires',()=>{
  const dir=fs.mkdtempSync(path.join(os.tmpdir(),'helmet-native-'));const exe=path.join(dir,process.platform==='win32'?'test.exe':'test');
  try{
    const compile=spawnSync(process.env.CXX||'g++',['-std=c++11','-Isrc/mask','test/eyes_native.cpp','src/mask/eyes/eyes.cpp','-o',exe],{encoding:'utf8'});
    assert.equal(compile.status,0,compile.stderr||String(compile.error));const run=spawnSync(exe,[],{encoding:'utf8'});
    assert.equal(run.status,0,run.stderr);const {startup,ota}=JSON.parse(fs.readFileSync('web/eyes.json','utf8'));
    const allRows=run.stdout.trim().split(/\r?\n/);
    const rows=allRows.filter(row=>!row.startsWith('ota,'));assert.equal(rows.length,18);
    for(const row of rows){const [age,...actual]=row.split(',').map(Number);assert.deepEqual(actual,duties({on:true,startupFlicker:true,color:[0,120,255,160],brightness:200},startup,age));}
    const otaRows=allRows.filter(row=>row.startsWith('ota,'));assert.equal(otaRows.length,5);
    for(const row of otaRows){const [,phase,...actual]=row.split(',');const expected=duties({otaIndicator:true},startup,Number(phase),ota);actual.forEach((value,i)=>assert.ok(Math.abs(Number(value)-expected[i])<=1));}
  }finally{fs.rmSync(dir,{recursive:true,force:true});}
});
