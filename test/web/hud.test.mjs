import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';

test('native C++ HUD canvas, 6/9-DOF IMU attitude, and runtime parallax compile and pass', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-hud-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'hud_test.exe' : 'hud_test');
  const lvglInc = path.join('.pio', 'libdeps', 'mask_emulator', 'lvgl');
  assert.ok(fs.existsSync(path.join(lvglInc, 'lvgl.h')), 'Run pio run -e mask_emulator first to populate LVGL headers');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Iinclude', '-Isrc/mask', `-I${lvglInc}`,
      '-DLV_CONF_INCLUDE_SIMPLE', '-DLV_LVGL_H_INCLUDE_SIMPLE',
      'test/hud_engine_native.cpp', '-o', exe
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('standalone parallax filter and gyro processor native tests pass', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-core-'));
  try {
    for (const [source, name] of [
      ['test/hud_parallax_native.cpp', 'parallax'],
      ['test/imu_filter_native.cpp', 'imu_filter'],
    ]) {
      const exe = path.join(dir, process.platform === 'win32' ? `${name}.exe` : name);
      const compile = spawnSync(process.env.CXX || 'g++', [
        '-std=c++11', '-Wall', '-Wextra', '-Iinclude', '-Isrc/mask', source, '-o', exe,
      ], { encoding: 'utf8' });
      assert.equal(compile.status, 0, compile.stderr || String(compile.error));
      const run = spawnSync(exe, [], { encoding: 'utf8' });
      assert.equal(run.status, 0, run.stderr || run.stdout);
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
