import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';

test('stabilised readouts hold, jump, follow and roll', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-readout-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'readout_test.exe' : 'readout_test');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/readout_native.cpp', 'test/lvgl_stub/lvgl_stub.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    const line = run.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(line, 'native fixture must print one JSON line');
    assert.deepEqual(JSON.parse(line), {
      tof: [1000, 1000, 1000, 1004, 1004, 1004, 1004, 1004,
            1004, 1004, 1004, 1004, 1004, 1002, 999, 996],
      g: [100, 100, 105, 105, 110, 110, 110, 100, 105, 105],
      g1: ['1.0', '1.0', '1.1', '1.1', '1.1', '1.1', '1.1', '1.0', '1.1', '1.1'],
      g2: ['1.00', '1.00', '1.05', '1.05', '1.10', '1.10', '1.10', '1.00', '1.05', '1.05'],
      hdg: [42, 43, 43, 43, 0, 0, 1],
      trend: { grow: [1, 1, 0], shrink: [-1, -1, 0] },
    });
    const hud = fs.readFileSync('src/mask/hud/hud_ui.cpp', 'utf8');
    assert.match(hud, /if \(t > 0\) return c_cyan\(\);/);
    assert.match(hud, /if \(t < 0\) return c_amber\(\);/);
    assert.match(fs.readFileSync('docs/hud-design-lab.html', 'utf8'),
      /return t > 0 \? '#00E5FF' : \(t < 0 \? '#FF6A00' : base\);/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
