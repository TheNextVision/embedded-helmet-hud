import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const CXX = process.env.CXX || 'g++';

function compile(dir, name, sources) {
  const exe = path.join(dir, process.platform === 'win32' ? `${name}.exe` : name);
  const result = spawnSync(CXX, [
    '-std=c++11', '-Wall', '-Wextra', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
    ...sources, '-o', exe,
  ], { encoding: 'utf8' });
  assert.equal(result.status, 0, result.stderr || String(result.error));
  return exe;
}

function run(exe) {
  const result = spawnSync(exe, [], { encoding: 'utf8' });
  assert.equal(result.status, 0, result.stderr || result.stdout);
  return result.stdout;
}

test('WP13 gesture detector, render feedback and persistence are non-vacuous', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-gesture-'));
  try {
    const detectorExe = compile(dir, 'gesture_detector', ['test/gesture_native.cpp']);
    const detectorOut = run(detectorExe);
    const fixtureLine = detectorOut.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(fixtureLine, 'gesture fixture must print one JSON line');
    const fixture = JSON.parse(fixtureLine);
    assert.deepEqual(fixture.constants, {
      nodRate: 60, yawLimit: 40, crossWindow: 0.9, release: 55,
      tiltDeg: 25, tiltRelease: 20, tiltHold: 1.2, tiltRate: 20,
      cooldown: 1.5, ringMs: 150, arcR: 26, ringR: 34,
    });
    assert.equal(fixture.defaultOff, true);
    assert.deepEqual(fixture.traces.nod.actions, ['nod']);
    assert.deepEqual(fixture.traces.shake.actions, ['shake']);
    assert.deepEqual(fixture.traces.tilt.actions, ['tiltRight']);
    assert.deepEqual(fixture.traces.slow.actions, []);
    assert.deepEqual(fixture.traces.noise.actions, []);
    assert.deepEqual(fixture.traces.turn.actions, []);
    assert.deepEqual(fixture.traces.off.actions, []);
    assert.deepEqual(fixture.traces.cooldown.actions, ['nod', 'nod']);
    assert.deepEqual(fixture.traces.blocked.actions, ['nod']);
    assert.ok(fixture.traces.nod.ring > 0);

    const renderExe = compile(dir, 'gesture_render', [
      'test/gesture_render_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp',
    ]);
    assert.match(run(renderExe), /gesture render tests passed/);

    // The gesture output must reach the real alert and persisted mode paths.
    const hud = fs.readFileSync('src/mask/hud/hud_ui.cpp', 'utf8');
    assert.match(hud, /hud_gesture::step\(g_gesture/);
    assert.match(hud, /hud_alert::ack\(g_alerts\)/);
    assert.match(hud, /hud_alert::dismiss\(g_alerts\)/);
    assert.match(hud, /g_gesture_mode_dir = hud_gesture::action_dir/);
    assert.match(hud, /render_gesture_overlay\(c\)/);
    assert.match(fs.readFileSync('src/mask/main.cpp', 'utf8'),
      /take_gesture_mode_request[\s\S]*step_hud_mode/);
    const web = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
    assert.match(web, /hud_gestures::load/);
    assert.match(web, /hud_gestures::save/);
    assert.match(web, /void step_hud_mode\(int8_t dir\)/);
    assert.match(web, /if \(hasGestures\) hudCfg\.gestures/);

    const index = fs.readFileSync('web/index.html', 'utf8');
    assert.match(index, /id="hud-gestures" type="checkbox" disabled>/);
    assert.match(fs.readFileSync('web/state.js', 'utf8'), /gestures:Number/);
    assert.match(fs.readFileSync('web/app.js', 'utf8'), /hud-gestures/);
    assert.match(fs.readFileSync('scripts/web_preview.py', 'utf8'), /gestures/);

    const lab = fs.readFileSync('docs/hud-design-lab.html', 'utf8');
    assert.match(lab, /id="chk-gestures"/);
    assert.match(lab, /function gestureStep/);
    assert.match(lab, /__labGestureFixture/);
    assert.match(lab, /gestureVisual/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
