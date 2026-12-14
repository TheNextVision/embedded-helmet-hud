import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

test('bootstyle action round-trips through the shared parser, store and snapshot', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-bootstyle-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'test.exe' : 'test');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Isrc/mask', 'test/boot_style_native.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /boot style: .* passed/);
    const source = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
    for (const call of [
      'hud_boot_style::apply',
      'hud_boot_style::load',
      'hud_boot_style::save',
      'hud_boot_style::json_field',
    ]) {
      assert.ok(source.includes(call), `web_control.cpp must call ${call}`);
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
