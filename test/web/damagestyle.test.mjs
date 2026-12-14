import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

test('damage-style module owns the NVS key, bound and snapshot field', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-damagestyle-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'test.exe' : 'test');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Isrc/mask', 'test/damage_style_native.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /damage style: .* passed/);

    const source = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
    for (const call of [
      'hud_damage_style::load',
      'hud_damage_style::save',
      'hud_damage_style::json_field',
      'hud_damage_style::max_value',
    ]) {
      assert.ok(source.includes(call), `web_control.cpp must call ${call}`);
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
