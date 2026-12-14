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

test('WP12 alert stack, render and ack wiring are non-vacuous', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-alert-'));
  try {
    const stackExe = compile(dir, 'alert_stack', ['test/alert_native.cpp']);
    const out = run(stackExe);
    const line = out.split(/\r?\n/).find((l) => l.startsWith('{'));
    assert.ok(line, 'alert fixture must print one JSON line');
    assert.deepEqual(JSON.parse(line), {
      geometry: {
        boxY: 106, boxH: 19, startW: 8, fullW: 224,
        durationMs: 3500, growMs: 120, typeMs: 18, warningMs: 3000, borderHalfMs: 250,
      },
      headers: {
        info: 'J.A.R.V.I.S. // MSG', caution: 'CAUTION', warning: 'WARNING',
      },
      colors: {
        info: 0x00e5ff, caution: 0xff6a00, warning: 0xff1a1a,
      },
      timing: { widths: [8, 197, 224], typed: [0, 1, 5, 6] },
      capacity: { count: 4, texts: ['B', 'C', 'D', 'E'], master: 'info' },
      ack: { cleared: 1, count: 3, texts: ['INFO', 'CAUTION', 'WARN-A'], master: 'warning' },
      expiry: { before: 1, after: 0 },
      border: [1, 0, 1, 0],
    });

    const renderExe = compile(dir, 'alert_render', [
      'test/alert_render_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp',
    ]);
    assert.match(run(renderExe), /alert render tests passed/);

    // The API action is only useful if it reaches the real HUD ack and the web
    // button sends it. These assertions fail when any link is removed.
    const firmware = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
    assert.match(firmware, /action == "ack" && server\.args\(\) == 2/);
    assert.match(firmware, /pendingAck = true/);
    assert.match(firmware, /ack_req = pendingAck/);
    assert.match(fs.readFileSync('src/mask/web/web_control.hpp', 'utf8'),
      /bool &ack_req/);
    assert.match(fs.readFileSync('src/mask/main.cpp', 'utf8'),
      /if \(req_ack\) hud_ui::ack_alerts\(\)/);
    assert.match(fs.readFileSync('web/index.html', 'utf8'),
      /id="hud-act-ack"/);
    assert.match(fs.readFileSync('web/app.js', 'utf8'),
      /action:'ack'/);
    assert.match(fs.readFileSync('scripts/web_preview.py', 'utf8'),
      /act=='ack'/);

    const lab = fs.readFileSync('docs/hud-design-lab.html', 'utf8');
    assert.match(lab, /id="fx-alert-info"/);
    assert.match(lab, /id="fx-alert-caution"/);
    assert.match(lab, /id="fx-alert-warning"/);
    assert.match(lab, /id="fx-alert-ack"/);
    assert.match(lab, /__labAlertFixture/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
