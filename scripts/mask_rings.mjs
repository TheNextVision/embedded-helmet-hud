#!/usr/bin/env node
/**
 * Generates closed horizontal rings from the mask mesh for lofting.
 *
 * Why horizontal: a watertight mesh yields closed contours on the Z plane.
 * Vertical slices through the thin shell split into many fragments that cannot
 * be reliably paired into rings.
 *
 * Usage: node scripts/mask_rings.mjs [--levels 12] [--points 28]
 * Output: docs/fusion/rings.json
 */
import fs from "node:fs";
import path from "node:path";

const DIR = path.resolve("docs/fusion");
const MM = 10;

function flag(name, fallback) {
  const index = process.argv.indexOf(name);
  return index >= 0 ? Number(process.argv[index + 1]) : fallback;
}

const LEVELS = flag("--levels", 12);
const POINTS = flag("--points", 28);

function buffer(file) {
  const raw = fs.readFileSync(path.join(DIR, file));
  return raw.buffer.slice(raw.byteOffset, raw.byteOffset + raw.byteLength);
}

const nodes = new Float32Array(buffer("nodes.f32"));
const tris = new Int32Array(buffer("tris.i32"));
const meta = JSON.parse(fs.readFileSync(path.join(DIR, "meta.json"), "utf8"));
const triCount = Math.floor(tris.length / 3);

const bbox = { x: [Infinity, -Infinity], y: [Infinity, -Infinity], z: [Infinity, -Infinity] };
for (let i = 0; i < nodes.length; i += 3) {
  for (const [axis, k] of [["x", 0], ["y", 1], ["z", 2]]) {
    bbox[axis][0] = Math.min(bbox[axis][0], nodes[i + k]);
    bbox[axis][1] = Math.max(bbox[axis][1], nodes[i + k]);
  }
}

const vertex = (index) => [nodes[3 * index], nodes[3 * index + 1], nodes[3 * index + 2]];

function sliceZ(zLevel) {
  const segments = [];
  for (let t = 0; t < triCount; t++) {
    const p = [vertex(tris[3 * t]), vertex(tris[3 * t + 1]), vertex(tris[3 * t + 2])];
    const hits = [];
    for (let e = 0; e < 3; e++) {
      const a = p[e];
      const b = p[(e + 1) % 3];
      const da = a[2] - zLevel;
      const db = b[2] - zLevel;
      if ((da > 0 && db < 0) || (da < 0 && db > 0)) {
        const s = da / (da - db);
        hits.push([a[0] + (b[0] - a[0]) * s, a[1] + (b[1] - a[1]) * s]);
      }
    }
    if (hits.length === 2) segments.push(hits);
  }
  return chain(segments);
}

function chain(segments, digits = 4) {
  const key = (p) => `${p[0].toFixed(digits)},${p[1].toFixed(digits)}`;
  const adjacency = new Map();
  segments.forEach((segment, index) => {
    for (const point of segment) {
      const k = key(point);
      if (!adjacency.has(k)) adjacency.set(k, []);
      adjacency.get(k).push(index);
    }
  });

  const used = new Array(segments.length).fill(false);
  const curves = [];

  for (let i = 0; i < segments.length; i++) {
    if (used[i]) continue;
    used[i] = true;
    const points = [segments[i][0], segments[i][1]];

    for (;;) {
      const k = key(points[points.length - 1]);
      const next = (adjacency.get(k) ?? []).find((j) => !used[j]);
      if (next === undefined) break;
      used[next] = true;
      points.push(key(segments[next][0]) === k ? segments[next][1] : segments[next][0]);
    }
    for (;;) {
      const k = key(points[0]);
      const previous = (adjacency.get(k) ?? []).find((j) => !used[j]);
      if (previous === undefined) break;
      used[previous] = true;
      points.unshift(key(segments[previous][0]) === k ? segments[previous][1] : segments[previous][0]);
    }

    curves.push({ closed: key(points[0]) === key(points[points.length - 1]), points });
  }
  return curves;
}

function area(points) {
  let sum = 0;
  for (let i = 0; i < points.length - 1; i++) {
    sum += points[i][0] * points[i + 1][1] - points[i + 1][0] * points[i][1];
  }
  return Math.abs(sum / 2);
}

/** Resamples a ring to `count` evenly spaced points (without duplicate endpoints). */
function resampleRing(points, count) {
  const ring = points.slice();
  if (Math.hypot(ring[0][0] - ring[ring.length - 1][0], ring[0][1] - ring[ring.length - 1][1]) < 1e-6) {
    ring.pop();
  }

  const cumulative = [0];
  for (let i = 1; i <= ring.length; i++) {
    const a = ring[i - 1];
    const b = ring[i % ring.length];
    cumulative.push(cumulative[i - 1] + Math.hypot(b[0] - a[0], b[1] - a[1]));
  }
  const total = cumulative[ring.length];

  const out = [];
  for (let k = 0; k < count; k++) {
    const target = (total * k) / count;
    let i = 1;
    while (i < cumulative.length - 1 && cumulative[i] < target) i++;
    const t = (target - cumulative[i - 1]) / (cumulative[i] - cumulative[i - 1] || 1);
    const a = ring[i - 1];
    const b = ring[i % ring.length];
    out.push([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t]);
  }
  return out;
}

const levels = [];
const zMin = bbox.z[0];
const zMax = bbox.z[1];

for (let i = 0; i < LEVELS; i++) {
  const t = 0.01 + (0.98 * i) / (LEVELS - 1);
  const z = zMin + (zMax - zMin) * t;
  const curves = sliceZ(z).filter((curve) => curve.closed && curve.points.length > 12);
  if (!curves.length) continue;

  curves.sort((a, b) => area(b.points) - area(a.points));
  const biggest = curves[0];
  if (area(biggest.points) * 100 < 120) continue;

  // Narrow, pointed contours (chin, brow tips, eye slits) cannot tolerate
  // dense sampling: chords self-intersect and Fusion receives multi-loop profiles.
  const spanMm = (Math.max(...biggest.points.map((p) => p[0])) - Math.min(...biggest.points.map((p) => p[0]))) * MM;
  const pointCount = spanMm < 45 || area(biggest.points) * 100 < 200 ? 16 : POINTS;
  const ring = resampleRing(biggest.points, pointCount);
  const holes = curves
    .slice(1)
    .filter((curve) => area(curve.points) * 100 > 80)
    .map((curve) => {
      const xs = curve.points.map((p) => p[0]);
      const ys = curve.points.map((p) => p[1]);
      return {
        area_mm2: +(area(curve.points) * 100).toFixed(1),
        bbox_mm: {
          x: [Math.round(Math.min(...xs) * MM), Math.round(Math.max(...xs) * MM)],
          y: [Math.round(Math.min(...ys) * MM), Math.round(Math.max(...ys) * MM)],
        },
        center_mm: [
          +(((Math.min(...xs) + Math.max(...xs)) / 2) * MM).toFixed(1),
          +(((Math.min(...ys) + Math.max(...ys)) / 2) * MM).toFixed(1),
        ],
      };
    });

  // Both mask halves are mirrored; normalize onto +X, otherwise the loft jumps
  // back and forth between sides.
  let ringMm = ring.map((p) => [+(p[0] * MM).toFixed(2), +(p[1] * MM).toFixed(2)]);
  const meanX = ringMm.reduce((sum, p) => sum + p[0], 0) / ringMm.length;
  if (meanX < 0) ringMm = ringMm.map(([x, y]) => [-x, y]);

  levels.push({
    z_mm: +(z * MM).toFixed(2),
    area_mm2: +(area(biggest.points) * 100).toFixed(1),
    ring_mm: ringMm,
    holes,
  });
}

// Keep only planes whose contour spans half the mask.
// Where eye slits split the contour, only a narrow fragment remains.
// In extreme regions (chin, brow tips), contours are naturally small.
const kept = levels.filter((level) => {
  const xs = level.ring_mm.map((point) => point[0]);
  const span = Math.max(...xs) - Math.min(...xs);
  const extreme = level.z_mm < -60 || level.z_mm > 100;
  return span >= (extreme ? 12 : 45);
});

/** Scaled-down copy of a ring at an extreme height (tip cap). */
function tipLevel(zMm, source, factor) {
  const cx = source.ring_mm.reduce((sum, p) => sum + p[0], 0) / source.ring_mm.length;
  const cy = source.ring_mm.reduce((sum, p) => sum + p[1], 0) / source.ring_mm.length;
  return {
    z_mm: +zMm.toFixed(2),
    area_mm2: +(source.area_mm2 * factor * factor).toFixed(1),
    ring_mm: source.ring_mm.map(([x, y]) => [+(cx + (x - cx) * factor).toFixed(2), +(cy + (y - cy) * factor).toFixed(2)]),
    holes: [],
  };
}

// The outermost tips have no closed contour of their own. So the shell
// reaches the measured height, the loft tapers into a scaled-down copy of the
// last ring at the exact extreme height.
const finalLevels = kept.slice();
if (finalLevels.length) {
  const bottom = finalLevels[0];
  const top = finalLevels[finalLevels.length - 1];
  const meshBottom = bbox.z[0] * MM;
  const meshTop = bbox.z[1] * MM;
  if (meshBottom < bottom.z_mm - 0.5) finalLevels.unshift(tipLevel(meshBottom, bottom, 0.25));
  if (meshTop > top.z_mm + 0.5) finalLevels.push(tipLevel(meshTop, top, 0.25));
}

fs.writeFileSync(path.join(DIR, "rings.json"), JSON.stringify({ mesh: meta, levels: finalLevels }, null, 2));

console.log(`Rings: ${finalLevels.length} of ${levels.length} levels, ${POINTS} points each`);
for (const level of finalLevels) {
  const xs = level.ring_mm.map((p) => p[0]);
  const ys = level.ring_mm.map((p) => p[1]);
  console.log(
    `  z=${String(level.z_mm).padStart(7)}  Area ${String(Math.round(level.area_mm2)).padStart(6)} mm2  x ${Math.round(Math.min(...xs))}..${Math.round(Math.max(...xs))}  y ${Math.round(Math.min(...ys))}..${Math.round(Math.max(...ys))}  Holes ${level.holes.length}`,
  );
}
