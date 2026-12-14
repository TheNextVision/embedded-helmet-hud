import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';

test('anti-aliased strokes use Wu coverage, max-blend halos and keep text crisp', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-aa-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'aa_test.exe' : 'aa_test');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/aa_native.cpp', 'test/lvgl_stub/lvgl_stub.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
