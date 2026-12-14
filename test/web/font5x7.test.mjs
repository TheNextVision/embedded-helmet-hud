import {test} from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

function between(source, start, end) {
  const from = source.indexOf(start);
  assert.ok(from >= 0, `missing ${start}`);
  const to = source.indexOf(end, from + start.length);
  assert.ok(to >= 0, `missing ${end}`);
  return source.slice(from, to);
}

function parseCppTable(source) {
  const block = between(source, 'static const Glyph5x7 kGlyphs[] = {', '};');
  const glyphs = new Map();
  for (const line of block.split('\n')) {
    const m = line.match(/\{'(.?)',\s*\{([^}]*)\}\}/);
    if (!m) continue;
    const rows = [...m[2].matchAll(/0x([0-9A-Fa-f]{2})/g)].map(v => parseInt(v[1], 16));
    if (rows.length !== 7) continue;
    glyphs.set(m[1], rows);
  }
  return glyphs;
}

function parseLabTable(source) {
  const block = between(source, 'const FONT_5X7 = {', '};');
  const glyphs = new Map();
  for (const line of block.split('\n')) {
    const m = line.match(/'(.)':\s*\[([^\]]*)\]/);
    if (!m) continue;
    const rows = [...m[2].matchAll(/0x([0-9A-Fa-f]{2})/g)].map(v => parseInt(v[1], 16));
    assert.equal(rows.length, 7, `Lab glyph ${m[1]} must have 7 rows`);
    glyphs.set(m[1], rows);
  }
  return glyphs;
}

const DIGITS = {
  '0': [0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E],
  '1': [0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E],
  '2': [0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F],
  '3': [0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E],
  '4': [0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02],
  '5': [0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E],
  '6': [0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E],
  '7': [0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08],
  '8': [0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E],
  '9': [0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C],
};

test('5x7 readout font is byte-identical in firmware and Design Lab', () => {
  const cpp = parseCppTable(fs.readFileSync('src/mask/hud/hud_canvas.hpp', 'utf8'));
  const lab = parseLabTable(fs.readFileSync('docs/hud-design-lab.html', 'utf8'));
  const required = '0123456789+-.:%*><MGC ';
  for (const ch of required) {
    assert.ok(cpp.has(ch), `C++ font lacks "${ch}"`);
    assert.ok(lab.has(ch), `Lab font lacks "${ch}"`);
  }
  assert.equal(cpp.size, required.length, 'C++ font has unexpected extra glyphs');
  assert.equal(lab.size, required.length, 'Lab font has unexpected extra glyphs');
  for (const ch of required) {
    assert.deepEqual(lab.get(ch), cpp.get(ch), `glyph "${ch}" differs`);
  }
  for (const [ch, rows] of Object.entries(DIGITS)) {
    assert.deepEqual(cpp.get(ch), rows, `glyph "${ch}" has the wrong shape`);
  }
  const cppSrc = fs.readFileSync('src/mask/hud/hud_canvas.hpp', 'utf8');
  const labSrc = fs.readFileSync('docs/hud-design-lab.html', 'utf8');
  assert.match(cppSrc, /const int char_w = 6;/);
  assert.match(labSrc, /const charW = 6;/);
});
