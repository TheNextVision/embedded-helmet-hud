import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import http from 'node:http';
import { spawn, spawnSync } from 'node:child_process';
import { damageSources } from '../../web/state.js';

const MODES = ['mark46', 'combat', 'flight', 'radar', 'diag', 'stealth', 'mark2', 'mark3', 'mark42'];
// The Design Lab must reproduce every firmware steady frame exactly. There is
// no allow-list: a different hash is a real firmware/Lab divergence.
const SOURCES = [
  'SRC: MARK XLVI // CIVIL WAR',
  'SRC: MARK XLII // IRON MAN 3',
  'SRC: MARK L // INFINITY WAR',
];

function chromePath() {
  const candidates = [
    process.env.CHROME_PATH,
    'C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
    path.join(process.env.LOCALAPPDATA || '', 'Google/Chrome/Application/chrome.exe'),
    '/usr/bin/google-chrome',
    '/usr/bin/chromium',
    '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
  ].filter(Boolean);
  return candidates.find(p => fs.existsSync(p));
}

function stopTree(child) {
  if (process.platform === 'win32') {
    spawnSync('taskkill', ['/PID', String(child.pid), '/T', '/F'], { stdio: 'ignore' });
  } else {
    child.kill('SIGKILL');
  }
}

async function waitFor(fn, label, attempts = 200) {
  for (let i = 0; i < attempts; i++) {
    const value = await fn();
    if (value) return value;
    await new Promise(r => setTimeout(r, 50));
  }
  throw new Error(`timeout: ${label}`);
}

function platePixels(frame) {
  let lit = 0;
  for (let y = 110; y <= 120; ++y) {
    for (let x = 42; x <= 197; ++x) {
      const i = (y * 240 + x) * 2;
      if (frame[i] || frame[i + 1]) ++lit;
    }
  }
  return lit;
}

test('firmware and Design Lab render the same 27 damage and 9 steady frames', async () => {
  assert.deepEqual(damageSources, SOURCES);
  for (const text of SOURCES) {
    for (const file of ['src/mask/hud/hud_ui.cpp', 'docs/hud-design-lab.html', 'web/state.js']) {
      assert.ok(fs.readFileSync(file, 'utf8').includes(text), `${file} must show ${text}`);
    }
  }
  const webIndex = fs.readFileSync('web/index.html', 'utf8');
  assert.ok(webIndex.includes('id="hud-damage-source"'));
  assert.ok(webIndex.includes(SOURCES[0]));

  const chrome = chromePath();
  assert.ok(chrome, 'Chrome is required for the live Design Lab parity test (set CHROME_PATH)');

  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-labparity-'));
  const frameDir = path.join(dir, 'frames');
  fs.mkdirSync(frameDir);
  const switchDir = path.join(dir, 'switch');
  fs.mkdirSync(switchDir);
  const profile = path.join(dir, 'profile');
  let server;
  let browser;
  try {
    const exe = path.join(dir, process.platform === 'win32' ? 'damage_parity.exe' : 'damage_parity');
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/damage_parity_native.cpp',
      'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp',
      '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [frameDir], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /27 written/);

    const readoutExe = path.join(dir, process.platform === 'win32' ? 'readout_parity.exe' : 'readout_parity');
    const readoutCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/readout_native.cpp', 'test/lvgl_stub/lvgl_stub.cpp', '-o', readoutExe,
    ], { encoding: 'utf8' });
    assert.equal(readoutCompile.status, 0, readoutCompile.stderr || String(readoutCompile.error));
    const readoutRun = spawnSync(readoutExe, [], { encoding: 'utf8' });
    assert.equal(readoutRun.status, 0, readoutRun.stderr || readoutRun.stdout);
    const readoutLine = readoutRun.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(readoutLine, 'readout fixture must print one JSON line');
    const readoutFixture = JSON.parse(readoutLine);

    const statusExe = path.join(dir, process.platform === 'win32' ? 'status.exe' : 'status');
    const statusCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/status_native.cpp', '-o', statusExe,
    ], { encoding: 'utf8' });
    assert.equal(statusCompile.status, 0, statusCompile.stderr || String(statusCompile.error));
    const statusRun = spawnSync(statusExe, [], { encoding: 'utf8' });
    assert.equal(statusRun.status, 0, statusRun.stderr || statusRun.stdout);
    const statusLine = statusRun.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(statusLine, 'status fixture must print one JSON line');
    const statusFixture = JSON.parse(statusLine);

    const alertExe = path.join(dir, process.platform === 'win32' ? 'alert.exe' : 'alert');
    const alertCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/alert_native.cpp', '-o', alertExe,
    ], { encoding: 'utf8' });
    assert.equal(alertCompile.status, 0, alertCompile.stderr || String(alertCompile.error));
    const alertRun = spawnSync(alertExe, [], { encoding: 'utf8' });
    assert.equal(alertRun.status, 0, alertRun.stderr || alertRun.stdout);
    const alertLine = alertRun.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(alertLine, 'alert fixture must print one JSON line');
    const alertFixture = JSON.parse(alertLine);

    const gestureExe = path.join(dir, process.platform === 'win32' ? 'gesture.exe' : 'gesture');
    const gestureCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/gesture_native.cpp', '-o', gestureExe,
    ], { encoding: 'utf8' });
    assert.equal(gestureCompile.status, 0, gestureCompile.stderr || String(gestureCompile.error));
    const gestureRun = spawnSync(gestureExe, [], { encoding: 'utf8' });
    assert.equal(gestureRun.status, 0, gestureRun.stderr || gestureRun.stdout);
    const gestureLine = gestureRun.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(gestureLine, 'gesture fixture must print one JSON line');
    const gestureFixture = JSON.parse(gestureLine);

    const profileExe = path.join(dir, process.platform === 'win32' ? 'profile.exe' : 'profile');
    const profileCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/profile_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp', '-o', profileExe,
    ], { encoding: 'utf8' });
    assert.equal(profileCompile.status, 0, profileCompile.stderr || String(profileCompile.error));
    const profileRun = spawnSync(profileExe, [], { encoding: 'utf8' });
    assert.equal(profileRun.status, 0, profileRun.stderr || profileRun.stdout);
    const profileLine = profileRun.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(profileLine, 'profile fixture must print one JSON line');
    const profileFixture = JSON.parse(profileLine);

    const switchExe = path.join(dir, process.platform === 'win32' ? 'switch_parity.exe' : 'switch_parity');
    const switchCompile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra', '-DHUD_TEST_HOOKS',
      '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/mode_switch_parity_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp', '-o', switchExe,
    ], { encoding: 'utf8' });
    assert.equal(switchCompile.status, 0, switchCompile.stderr || String(switchCompile.error));
    const switchRun = spawnSync(switchExe, [switchDir], { encoding: 'utf8' });
    assert.equal(switchRun.status, 0, switchRun.stderr || switchRun.stdout);
    assert.match(switchRun.stdout, /7 switch frames written/);

    let html = fs.readFileSync('docs/hud-design-lab.html', 'utf8');
    html = html.replace(/<script src="https:\/\/www\.gstatic\.com[^"]*"><\/script>/, '');
    server = http.createServer((req, res) => {
      if (req.url === '/lab.html') {
        res.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
        res.end(html);
      } else {
        res.writeHead(204);
        res.end();
      }
    });
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    const port = server.address().port;

    browser = spawn(chrome, [
      '--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`,
      '--no-first-run', '--no-default-browser-check', '--disable-gpu',
      '--disable-dev-shm-usage', '--hide-scrollbars', '--window-size=800,600',
      `http://127.0.0.1:${port}/lab.html`,
    ], { stdio: 'ignore' });

    const active = path.join(profile, 'DevToolsActivePort');
    await waitFor(() => fs.existsSync(active), 'DevToolsActivePort');
    const cdpPort = await waitFor(() => {
      try {
        const value = Number(fs.readFileSync(active, 'utf8').split(/\r?\n/)[0]);
        return Number.isInteger(value) && value > 0 ? value : null;
      } catch {
        return null;
      }
    }, 'DevToolsActivePort content');
    const wsUrl = await waitFor(async () => {
      try {
        const list = await (await fetch(`http://127.0.0.1:${cdpPort}/json/list`)).json();
        return list.find(t => t.type === 'page' && t.url.includes('/lab.html'))?.webSocketDebuggerUrl;
      } catch {
        return null;
      }
    }, 'Lab page target');

    const ws = new WebSocket(wsUrl);
    await new Promise((resolve, reject) => {
      ws.onopen = resolve;
      ws.onerror = reject;
    });
    let nextId = 1;
    const pending = new Map();
    const pageErrors = [];
    ws.onmessage = event => {
      const msg = JSON.parse(event.data);
      if (msg.method === 'Runtime.exceptionThrown') {
        pageErrors.push(msg.params.exceptionDetails.exception?.description ||
                        msg.params.exceptionDetails.text);
      }
      if (msg.method === 'Runtime.consoleAPICalled' && msg.params.type === 'error') {
        pageErrors.push(msg.params.args.map(a => a.value ?? a.description).join(' '));
      }
      if (msg.id && pending.has(msg.id)) {
        pending.get(msg.id)(msg);
        pending.delete(msg.id);
      }
    };
    const cmd = (method, params = {}) => new Promise((resolve, reject) => {
      const id = nextId++;
      pending.set(id, msg => msg.error ? reject(new Error(JSON.stringify(msg.error))) : resolve(msg.result));
      ws.send(JSON.stringify({ id, method, params }));
    });
    await cmd('Runtime.enable');
    try {
      await waitFor(async () => {
        const r = await cmd('Runtime.evaluate', {
          expression: 'typeof window.__labDamagePostFrame === "function" && ' +
            'typeof window.__labSwitchFrame === "function"',
          returnByValue: true,
        });
        return r.result.value === true;
      }, 'Lab damage hook', 600); // up to 30 s: the suite runs 21 parallel g++/Chrome tests
    } catch (error) {
      assert.fail(`${error.message}\nPage errors:\n${pageErrors.join('\n') || '(none)'}`);
    }

    try {
      for (let mode = 0; mode < 9; ++mode) {
        for (let style = 0; style < 3; ++style) {
          const reply = await cmd('Runtime.evaluate', {
            expression: `window.__labDamagePostFrame(${JSON.stringify(MODES[mode])},${style},12000)`,
            returnByValue: true,
          });
          assert.ok(!reply.exceptionDetails,
            `Lab damage hook threw: ${JSON.stringify(reply.exceptionDetails)}`);
          const lab = Buffer.from(reply.result.value, 'base64');
          const firmware = fs.readFileSync(path.join(frameDir, `${mode}-${style}.bin`));
          assert.equal(lab.length, firmware.length, `${MODES[mode]} ${style} byte length`);
          let mismatches = 0;
          let first = '';
          for (let i = 0; i < lab.length; i += 2) {
            if (lab[i] !== firmware[i] || lab[i + 1] !== firmware[i + 1]) {
              if (!first) {
                const p = i / 2;
                first = ` at (${p % 240},${Math.floor(p / 240)})`;
              }
              ++mismatches;
            }
          }
          if (process.env.LABPARITY_DEBUG && mismatches) {
            let shown = 0;
            for (let i = 0; i < lab.length && shown < 40; i += 2) {
              if (lab[i] !== firmware[i] || lab[i + 1] !== firmware[i + 1]) {
                const p = i / 2;
                console.log(`${MODES[mode]} ${style} (${p % 240},${Math.floor(p / 240)}) lab=${lab[i] | (lab[i + 1] << 8)} fw=${firmware[i] | (firmware[i + 1] << 8)}`);
                ++shown;
              }
            }
          }
          assert.equal(mismatches, 0, `${MODES[mode]} damage model ${style} differs${first}`);
          assert.ok(platePixels(lab) > 40, `${MODES[mode]} damage model ${style} source plate must stay legible`);
        }
      }
      // Mode-switch pixel contract: the Lab pixel map and the firmware
      // pure real-HUD 3-layer cylinder choreography must agree across 1350 ms.
      for (const elapsed of [0, 175, 1350, 360, 485, 740, 1055]) {
        const reply = await cmd('Runtime.evaluate', {
          expression: `window.__labSwitchFrame('mark46','combat',${elapsed})`,
          returnByValue: true,
        });
        assert.ok(!reply.exceptionDetails,
          `Lab switch hook threw: ${JSON.stringify(reply.exceptionDetails)}`);
        const lab = Buffer.from(reply.result.value, 'base64');
        const firmware = fs.readFileSync(path.join(switchDir, `${elapsed}.bin`));
        assert.equal(lab.length, firmware.length, `switch ${elapsed} ms byte length`);
        let mismatches = 0;
        let first = '';
        for (let i = 0; i < lab.length; i += 2) {
          if (lab[i] !== firmware[i] || lab[i + 1] !== firmware[i + 1]) {
            if (!first) {
              const p = i / 2;
              first = ` at (${p % 240},${Math.floor(p / 240)})`;
            }
            ++mismatches;
          }
        }
        if (process.env.LABPARITY_DEBUG) {
          let shown = 0;
          for (let i = 0; i < lab.length && shown < 20; i += 2) {
            if (lab[i] !== firmware[i] || lab[i + 1] !== firmware[i + 1]) {
              const p = i / 2;
              console.log(`switch ${elapsed} (${p % 240},${Math.floor(p / 240)}) lab=${lab[i] | (lab[i + 1] << 8)} fw=${firmware[i] | (firmware[i + 1] << 8)}`);
              ++shown;
            }
          }
          console.log(`switch ${elapsed} ms mismatches=${mismatches}${first}`);
        }
        assert.equal(mismatches, 0,
          `switch ${elapsed} ms differs${first}`);
      }

      // Steady-mode pixel contract: the Lab must reproduce the firmware steady
      // hashes from test/golden/mode_frames.txt.
      const steadyGolden = new Map();
      for (const line of fs.readFileSync(path.join('test', 'golden', 'mode_frames.txt'), 'utf8').split(/\r?\n/)) {
        if (!line || line.startsWith('#')) continue;
        const [m, kind, hash] = line.trim().split(/\s+/);
        if (kind === 'steady0') steadyGolden.set(m, hash);
      }
      const fnv = buf => {
        let h = 2166136261;
        for (const b of buf) { h ^= b; h = Math.imul(h, 16777619) >>> 0; }
        return h.toString(16).padStart(8, '0');
      };
      const divergent = [];
      for (let mode = 0; mode < 9; ++mode) {
        const reply = await cmd('Runtime.evaluate', {
          expression: `window.__labSteadyFrame(${JSON.stringify(MODES[mode])},0,0,8000)`,
          returnByValue: true,
        });
        assert.ok(!reply.exceptionDetails,
          `Lab steady hook threw: ${JSON.stringify(reply.exceptionDetails)}`);
        const lab = Buffer.from(reply.result.value, 'base64');
        const hash = fnv(lab);
        // The Lab calls the Suit Core diagnostic "diag"; the firmware golden
        // names it "suitcore".
        const goldenName = MODES[mode] === 'diag' ? 'suitcore' : MODES[mode];
        const firmware = steadyGolden.get(goldenName);
        if (hash !== firmware) divergent.push(`${MODES[mode]} (lab ${hash}, firmware ${firmware})`);
        if (process.env.LABPARITY_DEBUG) console.log(`steady ${MODES[mode]} lab=${hash} fw=${firmware}`);
      }
      assert.deepEqual(divergent, [],
        'every steady frame must match the firmware pixel-for-pixel');

      // WP17: render the same steady frame through the Day and Night profiles.
      // Day must lift every lit pixel out of the dim band, and Night must scale
      // halos differently from the untouched Standard frame.
      const profileFrame = async (value) => {
        const reply = await cmd('Runtime.evaluate', {
          expression: `window.__labSteadyFrame('mark46',0,0,8000,${value})`,
          returnByValue: true,
        });
        assert.ok(!reply.exceptionDetails,
          `Lab profile frame threw: ${JSON.stringify(reply.exceptionDetails)}`);
        return Buffer.from(reply.result.value, 'base64');
      };
      const day = await profileFrame(1);
      const night = await profileFrame(2);
      let dimLit = 0;
      for (let i = 0; i < day.length; i += 2) {
        const v = day[i] | (day[i + 1] << 8);
        if (!v) continue;
        const max8 = Math.max((((v >>> 11) & 31) * 255) / 31,
          (((v >>> 5) & 63) * 255) / 63, ((v & 31) * 255) / 31);
        if (max8 < 102) ++dimLit;
      }
      assert.equal(dimLit, 0, 'Day profile must lift every lit pixel to at least 40%');
      assert.notEqual(fnv(day), fnv(night), 'Day and Night frames must differ');

      // The arc and halo paths must use the profile width on real canvases.
      const probeReply = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify({arc0:__labArcProbe(0),arc1:__labArcProbe(1),' +
          'calib0:__labCalibProbe(0),calib1:__labCalibProbe(1),' +
          'halo0:__labHaloProbe(0,true),halo0off:__labHaloProbe(0,false),' +
          'halo1:__labHaloProbe(1,true),halo1off:__labHaloProbe(1,false),' +
          'halo2:__labHaloProbe(2,true),halo2off:__labHaloProbe(2,false)})',
        returnByValue: true,
      });
      assert.ok(!probeReply.exceptionDetails,
        `Lab arc/halo probe threw: ${JSON.stringify(probeReply.exceptionDetails)}`);
      const probes = JSON.parse(probeReply.result.value);
      assert.ok(probes.arc1.sum > probes.arc0.sum,
        'Day arc core must be wider than Standard');
      assert.ok(probes.calib1.sum > probes.calib0.sum,
        'Day calibration circles must be wider than Standard');
      assert.ok(probes.halo0.sum > probes.halo0off.sum,
        'Standard arc must draw a glow halo');
      assert.deepEqual(probes.halo1, probes.halo1off,
        'Day must suppress arc halos');
      assert.ok(probes.halo2.sum > probes.halo2off.sum,
        'Night arc must still draw its scaled halo');
      assert.ok(probes.halo2.sum - probes.halo2off.sum < probes.halo0.sum - probes.halo0off.sum,
        'Night arc halo must be dimmer than Standard');

      // WP16 reduced: the Lab's halo breath must match the firmware rule.
      const labBreathReply = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labHaloBreathFixture())',
        returnByValue: true,
      });
      assert.ok(!labBreathReply.exceptionDetails,
        `Lab halo-breath fixture threw: ${JSON.stringify(labBreathReply.exceptionDetails)}`);
      const labBreath = JSON.parse(labBreathReply.result.value);
      const firmwareBreath = [0.85, 1.0, 0.85, 0.7, 0.85];
      labBreath.forEach((value, i) => {
        assert.ok(Math.abs(value - firmwareBreath[i]) < 1e-5,
          `halo breath at sample ${i} diverged from firmware`);
      });

      // WP8: the Lab and firmware readout rules must produce the same stable
      // sequence from the same jitter fixture.
      const labReadout = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labReadoutFixture())',
        returnByValue: true,
      });
      assert.ok(!labReadout.exceptionDetails,
        `Lab readout fixture threw: ${JSON.stringify(labReadout.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labReadout.result.value), readoutFixture,
        'Lab readout rules diverged from firmware');

      // WP11: geometry, tone colours, classifications and blink/reveal rules.
      const labStatus = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labStatusFixture())',
        returnByValue: true,
      });
      assert.ok(!labStatus.exceptionDetails,
        `Lab status fixture threw: ${JSON.stringify(labStatus.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labStatus.result.value), statusFixture,
        'Lab Mark 46 status rules diverged from firmware');

      const labAlert = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labAlertFixture())',
        returnByValue: true,
      });
      assert.ok(!labAlert.exceptionDetails,
        `Lab alert fixture threw: ${JSON.stringify(labAlert.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labAlert.result.value), alertFixture,
        'Lab alert queue rules diverged from firmware');

      const labGesture = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labGestureFixture())',
        returnByValue: true,
      });
      assert.ok(!labGesture.exceptionDetails,
        `Lab gesture fixture threw: ${JSON.stringify(labGesture.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labGesture.result.value), gestureFixture,
        'Lab gesture rules diverged from firmware');

      // The actual Lab checkbox and overlay path, not only the pure fixture.
      const labSetting = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labGestureSetting())',
        returnByValue: true,
      });
      assert.ok(!labSetting.exceptionDetails,
        `Lab gesture setting hook threw: ${JSON.stringify(labSetting.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labSetting.result.value),
        { defaultChecked: false, initial: false, on: true, off: false },
        'Lab gesture checkbox must default off and round-trip its state');

      const labGestureOn = await cmd('Runtime.evaluate', {
        expression: 'window.__labGestureFrame(true)',
        returnByValue: true,
      });
      const labGestureOff = await cmd('Runtime.evaluate', {
        expression: 'window.__labGestureFrame(false)',
        returnByValue: true,
      });
      assert.ok(!labGestureOn.exceptionDetails && !labGestureOff.exceptionDetails,
        'Lab gesture frame hook threw');
      const onBuf = Buffer.from(labGestureOn.result.value, 'base64');
      const offBuf = Buffer.from(labGestureOff.result.value, 'base64');
      assert.equal(onBuf.length, 240 * 135 * 2);
      assert.equal(offBuf.length, onBuf.length);
      assert.ok(offBuf.every(b => b === 0), 'gestures off must draw nothing');
      const cyan565 = ((0 >> 3) << 11) | ((229 >> 2) << 5) | (255 >> 3);
      let cyanPixels = 0;
      for (let i = 0; i < onBuf.length; i += 2) {
        if ((onBuf[i] | (onBuf[i + 1] << 8)) === cyan565) ++cyanPixels;
      }
      assert.ok(cyanPixels > 0, 'Lab partial nod must draw the cyan ACK arc/label');

      const labProfile = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify(window.__labProfileFixture())',
        returnByValue: true,
      });
      assert.ok(!labProfile.exceptionDetails,
        `Lab profile fixture threw: ${JSON.stringify(labProfile.exceptionDetails)}`);
      assert.deepEqual(JSON.parse(labProfile.result.value), profileFixture,
        'Lab legibility profile rules diverged from firmware');

    } finally {
      ws.close();
    }
  } finally {
    if (browser) {
      const exited = new Promise(resolve => browser.once('exit', resolve));
      let timer;
      stopTree(browser);
      await Promise.race([exited, new Promise(resolve => { timer = setTimeout(resolve, 3000); })]);
      clearTimeout(timer);
    }
    if (server) await new Promise(resolve => server.close(resolve));
    try {
      fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
    } catch {
      // Windows may keep a short handle on the killed browser profile.
    }
  }
});
