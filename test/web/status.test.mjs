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

function fixture(exe) {
  const run = spawnSync(exe, [], { encoding: 'utf8' });
  assert.equal(run.status, 0, run.stderr || run.stdout);
  const line = run.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
  assert.ok(line, `${exe} must print one JSON line`);
  return JSON.parse(line);
}

const rgb565 = hex => (((hex >> 16) & 0xf8) << 8) |
                     (((hex >> 8) & 0xfc) << 3) |
                     ((hex & 0xf8) >> 3);

test('Mark 46 status table and render pin every I/T/A/E/C state', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-status-'));
  try {
    const statusExe = compile(dir, 'status', ['test/status_native.cpp']);
    const status = fixture(statusExe);

    assert.deepEqual(status, {
      geometry: {
        x: [34, 49, 30, 45, 60],
        y: [108, 108, 122, 122, 122],
        radius: 6, letterOffsetY: -2,
        revealStart: 0.54, revealStep: 0.045, revealSpan: 0.16,
        slideX: 18, slideY: 14, blinkMs: 500,
        proxEnter: 300, proxExit: 320,
      },
      letters: ['I', 'T', 'A', 'E', 'C'],
      toneColors: [0x00e5ff, 0xff6a00, 0xff1a1a, 0x0044aa, 0x007a99],
      table: [
        {
          inputs: { imu: true, tof: true, prox: false, clients: 1, eyes: true, clock: true },
          states: ['ok', 'ok', 'ok', 'ok', 'ok'],
          tones: ['cyan', 'cyan', 'cyan', 'cyan', 'cyan'],
        },
        {
          inputs: { imu: false, tof: true, prox: false, clients: 0, eyes: false, clock: false },
          states: ['fault', 'ok', 'degraded', 'degraded', 'degraded'],
          tones: ['red', 'cyan', 'dimblue', 'dimcyan', 'amber'],
        },
        {
          inputs: { imu: true, tof: false, prox: false, clients: 0, eyes: false, clock: false },
          states: ['ok', 'degraded', 'degraded', 'degraded', 'degraded'],
          tones: ['cyan', 'amber', 'dimblue', 'dimcyan', 'amber'],
        },
        {
          inputs: { imu: true, tof: true, prox: true, clients: 0, eyes: false, clock: false },
          states: ['ok', 'fault', 'degraded', 'degraded', 'degraded'],
          tones: ['cyan', 'red', 'dimblue', 'dimcyan', 'amber'],
        },
      ],
      clockVisible: [true, false],
      reveal: [0, 0.5, 1],
    });

    // Named state pins: a swapped channel or a lost range check fails here.
    assert.equal(status.table[1].states[0], 'fault');
    assert.equal(status.table[1].tones[2], 'dimblue', 'zero AP clients must dim, not go OK');
    assert.equal(status.table[2].tones[1], 'amber', 'out of range must degrade ToF');
    assert.equal(status.table[3].tones[1], 'red', 'proximity must be a ToF fault');

    const renderExe = compile(dir, 'status_render', [
      'test/status_render_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp',
    ]);
    const render = fixture(renderExe);
    const cyan = rgb565(0x00e5ff);
    const amber = rgb565(0xff6a00);
    const red = rgb565(0xff1a1a);
    const dimBlue = rgb565(0x0044aa);
    const dimCyan = rgb565(0x007a99);

    assert.deepEqual(render.healthy.present, [1, 1, 1, 1, 1]);
    assert.deepEqual(render.healthy.colors, [cyan, cyan, cyan, cyan, cyan]);
    assert.deepEqual(render.tofOut.colors, [cyan, amber, cyan, cyan, cyan]);
    assert.deepEqual(render.degraded.colors, [red, cyan, dimBlue, dimCyan, amber]);
    assert.deepEqual(render.fault.colors, [cyan, red, dimBlue, dimCyan, amber]);
    assert.deepEqual(render.clockHidden.present, [1, 1, 1, 1, 0],
      'unsynced clock must go dark for the 12500..12999 half');
    assert.deepEqual(render.bootEarly.present, [0, 0, 0, 0, 0],
      'no hex may appear before the 0.54 reveal start');
    assert.deepEqual(render.bootLate.present, [1, 1, 1, 1, 1],
      'all five hexes must be drawn by the end of the boot reveal');

    // Non-vacuous draws: the same cluster changes colour with the state.
    assert.notDeepEqual(render.healthy.colors, render.degraded.colors);
    assert.notDeepEqual(render.degraded.colors, render.fault.colors);
    assert.notEqual(render.degraded.colors[2], render.healthy.colors[2]);
    assert.notEqual(render.fault.colors[1], render.healthy.colors[1]);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
