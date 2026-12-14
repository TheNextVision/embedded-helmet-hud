import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import net from 'node:net';

function freePort() {
  return new Promise((resolve, reject) => {
    const server = net.createServer();
    server.on('error', reject);
    server.listen(0, '127.0.0.1', () => {
      const { port } = server.address();
      server.close(() => resolve(port));
    });
  });
}

async function waitForState(base, timeoutMs = 15000) {
  const started = Date.now();
  while (Date.now() - started < timeoutMs) {
    try {
      const response = await fetch(`${base}/api/state`);
      if (response.ok) return response.json();
    } catch {
      // The server is still starting.
    }
    await new Promise((resolve) => setTimeout(resolve, 100));
  }
  throw new Error(`preview server did not start at ${base}`);
}

async function postAction(base, body) {
  const response = await fetch(`${base}/api/hud/action`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body,
  });
  return { status: response.status, json: await response.json() };
}

async function postHud(base, body) {
  const response = await fetch(`${base}/api/hud`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body,
  });
  return { status: response.status, json: await response.json() };
}

test('preview bootstyle action stores a valid style and rejects malformed input', async (t) => {
  const port = await freePort();
  const base = `http://127.0.0.1:${port}`;
  const python = process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3');
  const child = spawn(python, ['scripts/web_preview.py'], {
    cwd: process.cwd(),
    env: { ...process.env, WEB_PREVIEW_PORT: String(port) },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let stderr = '';
  child.stderr.on('data', (chunk) => { stderr += chunk; });
  t.after(() => { child.kill(); });

  const initial = await waitForState(base);
  assert.ok(Number.isInteger(initial.hud.bootStyle), stderr);
  // WP14: the preview mirrors the firmware status fields and their validity.
  assert.equal(typeof initial.hud.freeHeapKb, 'number');
  assert.equal(initial.hud.freeHeapValid, true);
  assert.equal(typeof initial.hud.frameMs, 'number');
  assert.equal(initial.hud.frameTimeValid, true);
  assert.equal(typeof initial.hud.wifiTxDbm, 'number');
  assert.equal(initial.hud.wifiTxValid, true);
  const revision = initial.revision;
  const boot = initial.boot;

  // Walk both valid bounds and one inner value: narrowing or widening the clamp
  // in the Python handler must break this test.
  let step = 0;
  for (const style of [4, 0, 2]) {
    const accepted = await postAction(base, `boot=${boot}&action=bootstyle&style=${style}`);
    assert.equal(accepted.status, 200, stderr);
    assert.equal(accepted.json.hud.bootStyle, style);
    assert.equal(accepted.json.revision, revision + ++step);
  }

  const fresh = await (await fetch(`${base}/api/state`)).json();
  assert.equal(fresh.hud.bootStyle, 2);
  assert.equal(fresh.revision, revision + step);

  for (const body of [
    `boot=${boot}&action=bootstyle&style=5`,
    `boot=${boot}&action=bootstyle&style=-1`,
    `boot=${boot}&action=bootstyle&style=x`,
    `boot=${boot}&action=bootstyle`,
    `boot=${boot}&action=bootstyle&style=2&extra=1`,
  ]) {
    const rejected = await postAction(base, body);
    assert.equal(rejected.status, 400, `${body} must be rejected`);
  }

  const wrongAction = await postAction(base, `boot=${boot}&action=bootstyles&style=1`);
  assert.equal(wrongAction.status, 200);
  assert.equal(wrongAction.json.hud.bootStyle, 2);
  assert.equal(wrongAction.json.revision, revision + step);
});

test('preview ack accepts exactly boot+action and rejects extra fields', async (t) => {
  const port = await freePort();
  const base = `http://127.0.0.1:${port}`;
  const python = process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3');
  const child = spawn(python, ['scripts/web_preview.py'], {
    cwd: process.cwd(),
    env: { ...process.env, WEB_PREVIEW_PORT: String(port) },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let stderr = '';
  child.stderr.on('data', (chunk) => { stderr += chunk; });
  t.after(() => { child.kill(); });

  const initial = await waitForState(base);
  const accepted = await postAction(base, `boot=${initial.boot}&action=ack`);
  assert.equal(accepted.status, 200, stderr);
  assert.equal(accepted.json.revision, initial.revision + 1);

  const extra = await postAction(base, `boot=${initial.boot}&action=ack&extra=1`);
  assert.equal(extra.status, 400, 'ack must reject extra fields');

  // The shared boot token check runs before the action parser, exactly as in
  // firmware: a stale or missing boot is a restart, not a malformed ack.
  const stale = await postAction(base, 'action=ack');
  assert.equal(stale.status, 409);

  const fresh = await (await fetch(`${base}/api/state`)).json();
  assert.equal(fresh.revision, initial.revision + 1);
});

test('preview hud command stores the damage model and rejects invalid values', async (t) => {
  const port = await freePort();
  const base = `http://127.0.0.1:${port}`;
  const python = process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3');
  const child = spawn(python, ['scripts/web_preview.py'], {
    cwd: process.cwd(),
    env: { ...process.env, WEB_PREVIEW_PORT: String(port) },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let stderr = '';
  child.stderr.on('data', (chunk) => { stderr += chunk; });
  t.after(() => { child.kill(); });

  const initial = await waitForState(base);
  assert.equal(initial.hud.damageStyle, 0, stderr);
  let revision = initial.revision;
  const boot = initial.boot;
  const body = (stylePart) =>
    `boot=${boot}&revision=${revision}&mode=0&backlight=242&glow=1&eyeSync=1` +
    `&impactGlitch=1&battleDamage=1${stylePart}&autoSleep=0&maxOffsetX=60` +
    `&maxOffsetY=24&returnMs=380&damping=105`;

  // Walk both valid bounds and the middle value: narrowing or shifting the
  // clamp in the Python handler must break this test.
  for (const style of [2, 0, 1]) {
    const before = revision;
    const accepted = await postHud(base, body(`&damageStyle=${style}`));
    assert.equal(accepted.status, 200, stderr);
    assert.equal(accepted.json.hud.damageStyle, style);
    revision = accepted.json.revision;
    assert.equal(revision, before + 1);
  }

  // Omitting the field leaves the stored model unchanged.
  const omitted = await postHud(base, body(''));
  assert.equal(omitted.status, 200, stderr);
  assert.equal(omitted.json.hud.damageStyle, 1);
  revision = omitted.json.revision;

  for (const value of ['3', '-1', 'x']) {
    const rejected = await postHud(base, body(`&damageStyle=${value}`));
    assert.equal(rejected.status, 400, `${value} must be rejected`);
  }

  const fresh = await (await fetch(`${base}/api/state`)).json();
  assert.equal(fresh.hud.damageStyle, 1);
  assert.equal(fresh.revision, revision);

  // WP6: the AA flag is boolean and round-trips.
  for (const value of ['x', '2']) {
    assert.equal((await postHud(base, body(`&aaLines=${value}`))).status, 400, `${value} must be rejected`);
  }
  const aaOff = await postHud(base, body('&aaLines=0'));
  assert.equal(aaOff.status, 200, stderr);
  assert.equal(aaOff.json.hud.aaLines, false);
  revision = aaOff.json.revision;

  // WP13: head gestures are opt-in and round-trip as a boolean.
  assert.equal(initial.hud.gestures, false);
  for (const value of ['x', '2']) {
    assert.equal((await postHud(base, body(`&gestures=${value}`))).status, 400, `${value} must be rejected`);
  }
  const gesturesOn = await postHud(base, body('&gestures=1'));
  assert.equal(gesturesOn.status, 200, stderr);
  assert.equal(gesturesOn.json.hud.gestures, true);
  revision = gesturesOn.json.revision;
  const gesturesOff = await postHud(base, body('&gestures=0'));
  assert.equal(gesturesOff.status, 200, stderr);
  assert.equal(gesturesOff.json.hud.gestures, false);
  revision = gesturesOff.json.revision;

  // WP17: the profile is 0..3 and round-trips.
  assert.equal(initial.hud.profile, 0);
  for (const value of ['x', '4', '-1']) {
    assert.equal((await postHud(base, body(`&profile=${value}`))).status, 400, `${value} must be rejected`);
  }
  for (const value of [1, 2, 3, 0]) {
    const profile = await postHud(base, body(`&profile=${value}`));
    assert.equal(profile.status, 200, stderr);
    assert.equal(profile.json.hud.profile, value);
    revision = profile.json.revision;
  }

  // WP4: the centre correction is signed and bounded, the grid is boolean.
  for (const [name, value] of [['centerDx', 99], ['centerDx', -21], ['centerDy', 13], ['centerDy', -13]]) {
    const rejected = await postHud(base, body(`&${name}=${value}`));
    assert.equal(rejected.status, 400, `${name}=${value} must be rejected`);
  }
  const centred = await postHud(base, body('&centerDx=-5&centerDy=3&calibGrid=1'));
  assert.equal(centred.status, 200, stderr);
  assert.equal(centred.json.hud.centerDx, -5);
  assert.equal(centred.json.hud.centerDy, 3);
  assert.equal(centred.json.hud.calibGrid, true);
});
