import {test} from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {envelope,duties,acceptSnapshot,phaseAt,eyeCommand,hudCommand,validOtaPassword,validAlertText} from '../../web/state.js';
const {startup}=JSON.parse(fs.readFileSync('web/eyes.json','utf8'));
const eyes={on:true,startupFlicker:true,color:[0,120,255,160],brightness:200,startupElapsedMs:20};
test('startup flickers once and remains solid indefinitely',()=>{
  assert.equal(envelope(eyes,startup,0),0);assert.equal(envelope(eyes,startup,35),.5);
  assert.equal(envelope(eyes,startup,70),1);assert.equal(envelope(eyes,startup,100),.54);
  assert.equal(envelope(eyes,startup,130),.08);assert.equal(envelope(eyes,startup,170),.5);
  assert.equal(envelope(eyes,startup,210),.92);assert.equal(envelope(eyes,startup,290),.04);
  assert.equal(envelope(eyes,startup,380),1);
  assert.equal(startup.frames.filter((frame,i)=>i>0&&frame[1]<startup.frames[i-1][1]).length,2);
  for(const t of [780,1000,3200,10000,4294967295])assert.equal(envelope(eyes,startup,t),1);
  assert.equal(envelope({...eyes,on:false},startup,10000),0);
  assert.equal(envelope({...eyes,startupFlicker:false},startup,0),1);
});
test('RGBW channels share gamma and brightness',()=>{
  assert.deepEqual(duties({...eyes,brightness:0},startup,460),[0,0,0,0]);
  assert.deepEqual(duties({...eyes,color:[255,128,0,255],brightness:255},startup,460),[255,64,0,255]);
});
test('reconnection accepts new boots and rejects stale revisions',()=>{
  const state={boot:'one',revision:4};assert.equal(acceptSnapshot(state,{boot:'one',revision:3}),false);
  assert.equal(acceptSnapshot(state,{boot:'two',revision:1}),true);
  assert.equal(phaseAt({eyes},1000,1100,20),130);
});
test('commands carry explicit power and preference, no periodic effects',()=>{
  const form=eyeCommand({boot:'x',revision:3,eyes},{on:false});assert.equal(form.get('on'),'0');
  assert.equal(form.get('startupFlicker'),'1');assert.equal([...form.keys()].length,9);assert.equal(form.has('effect'),false);
});
test('OTA accepts only 8–64 visible ASCII characters',()=>{
  for(const good of ['test-password-123','a'.repeat(64),'abcDEF!123'])assert.ok(validOtaPassword(good));
  for(const bad of ['short','a'.repeat(65),'hello world','pässword','abc\n12345'])assert.equal(validOtaPassword(bad),false);
});
test('hudCommand serializes mode, backlight, optics toggles, and parallax tuning',()=>{
  const snap={boot:'b1',revision:7,hud:{mode:0,backlight:242,glow:true,eyeSync:true,impactGlitch:true,battleDamage:false,damageStyle:1,autoSleep:false,maxOffsetX:60,maxOffsetY:24,returnMs:380,damping:105,centerDx:-6,centerDy:3,calibGrid:false,aaLines:true,gestures:false}};
  const form=hudCommand(snap,{mode:3,glow:false,battleDamage:true,damageStyle:2,autoSleep:true,damping:120,centerDx:-4,calibGrid:true});
  assert.equal(form.get('boot'),'b1');
  assert.equal(form.get('revision'),'7');
  assert.equal(form.get('mode'),'3');
  assert.equal(form.get('glow'),'0');
  assert.equal(form.get('battleDamage'),'1');
  assert.equal(form.get('damageStyle'),'2');
  assert.equal(form.get('autoSleep'),'1');
  assert.equal(form.get('damping'),'120');
  // The centre correction and the calibration grid add three fields (WP4).
  assert.equal(form.get('centerDx'),'-4');
  assert.equal(form.get('centerDy'),'3');
  assert.equal(form.get('calibGrid'),'1');
  assert.equal(form.get('aaLines'),'1');
  assert.equal(form.get('gestures'),'0');
  assert.equal(form.get('profile'),'0');
  assert.equal([...form.keys()].length,20);
});
test('validAlertText accepts 1–28 printable ASCII characters only',()=>{
  assert.equal(validAlertText('INCOMING CALL: PEPPER'),true);
  assert.equal(validAlertText(''),false);
  assert.equal(validAlertText('A'.repeat(29)),false);
  assert.equal(validAlertText('ÜBERHITZUNG'),false);
});
test('mobile web UI keeps matching German HTML fallbacks and complete EN translations',()=>{
  const html=fs.readFileSync('web/index.html','utf8');
  const app=fs.readFileSync('web/app.js','utf8');
  const start=app.indexOf('const EN={');
  const en=app.slice(start,app.indexOf('};',start)+2);
  const decode=v=>v.replace(/&amp;/g,'&').replace(/&lt;/g,'<').replace(/&gt;/g,'>');
  const keys=[...html.matchAll(/data-i18n="([^"]+)"[^>]*>([^<]*)</g)];
  assert.ok(keys.length>40);
  for(const [,rawK,rawV] of keys){
    const k=decode(rawK),v=decode(rawV);
    assert.equal(v,k,`HTML fallback must match German key ${k}`);
    if(k!=='HUD'){
      assert.ok(en.includes("'"+k+"'")||en.includes('"'+k+'"'),`missing EN translation for ${k}`);
    }
  }
});
