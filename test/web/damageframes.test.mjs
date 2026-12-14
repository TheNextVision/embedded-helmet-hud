import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

test('real hud_ui renders 27 distinct mode/damage-model frames', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-damageframes-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'damage.exe' : 'damage');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/damage_frames_native.cpp',
      'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp',
      '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /27 mode\/model combinations/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
