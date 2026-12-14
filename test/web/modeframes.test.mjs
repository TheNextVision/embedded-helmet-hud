import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';

// Golden baseline for WP5 and every later render package. Regenerate the file
// test/golden/mode_frames.txt ONLY on purpose and say so in the commit message.
const GOLDEN = path.join('test', 'golden', 'mode_frames.txt');

function readGolden() {
  const lines = fs.readFileSync(GOLDEN, 'utf8').split(/\r?\n/);
  const map = new Map();
  for (const line of lines) {
    if (!line || line.startsWith('#')) continue;
    const [mode, kind, hash] = line.trim().split(/\s+/);
    map.set(`${mode} ${kind}`, hash);
  }
  return map;
}

test('all 9 modes keep their golden frame hashes (steady, proximity, boot, open)', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-frames-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'frames.exe' : 'frames');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/mode_frames_native.cpp', 'src/mask/hud/hud_ui.cpp', 'test/lvgl_stub/lvgl_stub.cpp',
      '-o', exe,
    ], {encoding: 'utf8'});
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], {encoding: 'utf8'});
    assert.equal(run.status, 0, run.stderr || run.stdout);

    const golden = readGolden();
    const actual = new Map();
    for (const line of run.stdout.split(/\r?\n/)) {
      // Only "<mode> <kind> <hash>" lines are frames; the program also prints
      // one plain status line for the WP4 centre-shift check.
      if (!/^\w+ \w+ [0-9a-f]{8}$/.test(line.trim())) continue;
      const [mode, kind, hash] = line.trim().split(/\s+/);
      actual.set(`${mode} ${kind}`, hash);
    }
    assert.equal(actual.size, 63, 'expected 9 modes x 7 frames');
    for (const [key, hash] of golden) {
      assert.equal(actual.get(key), hash, `frame changed: ${key}`);
    }
  } finally {
    fs.rmSync(dir, {recursive: true, force: true});
  }
});
