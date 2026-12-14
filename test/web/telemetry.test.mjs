import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

// The Arduino status path cannot run on the host. This test pins the wiring
// statically and runs the native window/render test; the five PlatformIO
// builds prove the ESP32-only calls compile.
test('WP14 frame-time window and Suit Core sparkline rendering are non-vacuous', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-telemetry-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'telemetry.exe' : 'telemetry');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra',
      '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/telemetry_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /telemetry window, reflow and sparkline render OK/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('WP14 telemetry is measured and carried through the status path', () => {
  const main = fs.readFileSync('src/mask/main.cpp', 'utf8');
  const web = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
  const preview = fs.readFileSync('scripts/web_preview.py', 'utf8');
  const lab = fs.readFileSync('docs/hud-design-lab.html', 'utf8');

  // The timer starts before the real render call and stops only after the
  // LVGL handler has run the flush callback.
  const begin = main.indexOf('begin_frame_measurement();');
  const update = main.indexOf('hud_ui::update(in);');
  const flush = main.indexOf('lv_refr_now(NULL);');
  const finish = main.indexOf('finish_frame_measurement();');
  const publish = main.indexOf('web_control::publish_telemetry(in);');
  assert.ok(begin >= 0 && update > begin, 'frame timer starts before hud_ui::update');
  assert.ok(flush > update && finish > flush, 'frame timer stops after the forced LVGL flush');
  assert.ok(publish > finish, 'status publishes the completed frame sample');
  assert.ok(main.includes('frame_start_us = now_us();'), 'frame timer uses a real clock');
  assert.ok(main.includes('uint8_t measured_fps = 0;'), 'FPS is N/A before its first window');
  assert.ok(main.includes('ESP.getFreeHeap()'), 'internal heap is measured');
  assert.ok(main.includes('esp_wifi_get_max_tx_power'), 'Wi-Fi TX power is measured');
  assert.ok(main.includes('in.frame_time_valid = measured_frame_valid;'),
    'the first frame is not reported as a made-up zero');
  assert.ok(main.includes('web_control::publish_telemetry(in);'),
    'the measured HudInput is published to the status path');

  for (const field of [
    'telemFreeHeapKb = in.free_heap_kb',
    'telemFreeHeapValid = in.free_heap_valid',
    'telemFrameMs = in.frame_ms',
    'telemFrameTimeValid = in.frame_time_valid',
    'telemWifiTxDbm = in.wifi_tx_dbm',
    'telemWifiTxValid = in.wifi_tx_valid',
  ]) {
    assert.ok(web.includes(field), `snapshot path must copy ${field}`);
  }
  for (const field of ['freeHeapKb', 'freeHeapValid', 'frameMs',
    'frameTimeValid', 'wifiTxDbm', 'wifiTxValid']) {
    assert.ok(web.includes(`\\\"${field}\\\"`), `snapshot must expose ${field}`);
    assert.ok(preview.includes(`'${field}'`), `preview must expose ${field}`);
  }

  // The Lab mirrors the reflow and the rolling sparkline rather than a static
  // 35 FPS mock: frameHistory is fed every browser frame.
  assert.ok(lab.includes('frameHistory.shift();'));
  assert.ok(lab.includes("state.frameHistory.push(Math.max(1, Math.min(65535, Math.round(rawDt * 1000))));"));
  assert.ok(lab.includes('FRAME:${frameMs}MS'));
  assert.ok(lab.includes("state.freeHeapValid ? `HEAP:${state.freeHeapKb}K` : 'HEAP:N/A'"));
  assert.ok(fs.readFileSync('src/mask/hud/hud_ui.cpp', 'utf8').includes('TXMAX:'));
  assert.ok(lab.includes('TXMAX:'));
  assert.ok(lab.includes('ctx.fillRect(x, sparkY(33), 1, 1)'));
});
