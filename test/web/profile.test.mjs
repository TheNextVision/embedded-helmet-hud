import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

test('WP17 Day/Night/Auto profiles are pure, persisted and wired through the UI', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'helmet-profile-'));
  const exe = path.join(dir, process.platform === 'win32' ? 'profile.exe' : 'profile');
  try {
    const compile = spawnSync(process.env.CXX || 'g++', [
      '-std=c++11', '-Wall', '-Wextra',
      '-Itest/lvgl_stub', '-Iinclude', '-Isrc/mask',
      'test/profile_native.cpp', 'src/mask/hud/hud_ui.cpp',
      'test/lvgl_stub/lvgl_stub.cpp', '-o', exe,
    ], { encoding: 'utf8' });
    assert.equal(compile.status, 0, compile.stderr || String(compile.error));
    const run = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(run.status, 0, run.stderr || run.stdout);
    assert.match(run.stdout, /profile native tests passed/);

    const line = run.stdout.split(/\r?\n/).find(l => l.startsWith('{'));
    assert.ok(line, 'profile fixture must print one JSON line');
    const fixture = JSON.parse(line);
    assert.deepEqual(fixture.constants,
      { dayFloor: 230, nightCap: 110, below: 0.40, to: 0.55, nightHalo: 0.6 });
    assert.deepEqual(fixture.width, [1, 2, 1, 1]);
    assert.deepEqual(fixture.halo, [1, 1, 0.6, 1]);
    assert.deepEqual(fixture.resolve.find(x => x[0] === 3 && x[1] === 1 && x[2] === 8), [3, 1, 8, 1]);
    assert.deepEqual(fixture.resolve.find(x => x[0] === 3 && x[1] === 1 && x[2] === 18), [3, 1, 18, 0]);
    const black = fixture.lift.find(x => x[0] === 0);
    assert.deepEqual(black, [0, 0]);
    assert.ok(fixture.lift.find(x => x[0] === 2048)[1] !== 2048);
    assert.deepEqual(fixture.backlight.find(x => x[0] === 25 && x[1] === 1), [25, 1, 230]);
    assert.deepEqual(fixture.backlight.find(x => x[0] === 255 && x[1] === 2), [255, 2, 110]);

    const pure = fs.readFileSync('src/mask/hud/hud_profile.hpp', 'utf8');
    for (const text of [
      'enum class LegibilityProfile',
      'AutoClock',
      'kDayBacklightFloor = 230',
      'kNightBacklightCap = 110',
      'kDayLiftBelow = 0.40f',
      'kDayLiftTo = 0.55f',
      'kNightHaloScale = 0.6f',
      'day_lift_565',
    ]) assert.ok(pure.includes(text), `profile rules must contain ${text}`);

    const types = fs.readFileSync('src/mask/hud/hud_types.hpp', 'utf8');
    assert.match(types, /LegibilityProfile profile = LegibilityProfile::Standard/);
    const setting = fs.readFileSync('src/mask/web/hud_profile.hpp', 'utf8');
    assert.ok(setting.includes('"hudprof"'), 'NVS key is hudprof');
    assert.ok(setting.includes('"profile"'), 'JSON key is profile');

    const hud = fs.readFileSync('src/mask/hud/hud_ui.cpp', 'utf8');
    for (const text of [
      'resolve_profile(g_settings.profile, g_clock_valid,',
      'bl = profile_backlight(bl, profile)',
      'profile_aa_width(active_profile)',
      'profile_halo_scale(active_profile)',
      'profile_halos_enabled(active_profile)',
      'if (day_profile) c.lift_day()',
    ]) assert.ok(hud.includes(text), `HUD must apply ${text}`);

    const web = fs.readFileSync('src/mask/web/web_control.cpp', 'utf8');
    assert.match(web, /hud_profile::load/);
    assert.match(web, /hud_profile::save/);
    assert.match(web, /hud_profile::json_field/);
    assert.match(web, /hasProfile && !number\("profile"/);
    assert.match(fs.readFileSync('web/index.html', 'utf8'), /id="hud-profile"/);
    assert.match(fs.readFileSync('web/app.js', 'utf8'), /'hud-profile'/);
    assert.match(fs.readFileSync('web/state.js', 'utf8'), /profile:hud.profile/);
    const preview = fs.readFileSync('scripts/web_preview.py', 'utf8');
    assert.match(preview, /'profile':0/);
    assert.match(preview, /invalid profile/);

    const lab = fs.readFileSync('docs/hud-design-lab.html', 'utf8');
    for (const text of [
      'function resolveProfile',
      'function dayLift565',
      'function applyProfilePost',
      'function profileBacklightAlpha',
      'function profileAAWidth',
      'function profileHaloScale',
      '__labProfileFixture',
      'sel-profile',
      'const arcWidth = profileAAWidth()',
      'state.aaLines && !dmgExactMath',
      'plotLineAA(x0, y0, x1, y1, arcHalo, 3, true)',
      'ctx.lineWidth = profileDay() && state.aaLines ? 2 : 1',
      '!arcDay && state.glow && arcHalo',
    ]) assert.ok(lab.includes(text), `Lab must mirror ${text}`);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
