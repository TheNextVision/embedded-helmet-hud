#!/usr/bin/env node
/**
 * Measures the mask mesh exported from Fusion (docs/fusion/nodes.f32 + tris.i32).
 *
 * Outputs: bounding box, symmetry, horizontal section curves (Z planes) with
 * lengths, areas, and extents. Basis for parametric reconstruction — replaces
 * proportion guessing with measured values.
 *
 * Usage: node scripts/mask_analyze.mjs [--levels 16] [--json]
 */
import fs from "node:fs";
import path from "node:path";

const DIR = path.resolve("docs/fusion");
const LEVELS = Number(getFlag("--levels") ?? 14);
const AS_JSON = process.argv.includes("--json");

function getFlag(name) {
  const index = process.argv.indexOf(name);
  return index >= 0 ? process.argv[index + 1] : undefined;
}

/** Fusion stores values internally in cm; output in mm. */
const MM = 10;

function readBuffer(filePath) {
  const buf = fs.readFileSync(filePath);
  return buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength);
}

const nodes = new Float32Array(readBuffer(path.join(DIR, "nodes.f32")));
const tris = new Int32Array(readBuffer(path.join(DIR, "tris.i32")));
const meta = JSON.parse(fs.readFileSync(path.join(DIR, "meta.json"), "utf8"));
const triCount = Math.floor(tris.length / 3);

const bbox = { x: [Infinity, -Infinity], y: [Infinity, -Infinity], z: [Infinity, -Infinity] };
for (let i = 0; i < nodes.length; i += 3) {
  for (const [axis, offset] of [["x", 0], ["y", 1], ["z", 2]]) {
    const value = nodes[i + offset];
    if (value < bbox[axis][0]) bbox[axis][0] = value;
    if (value > bbox[axis][1]) bbox[axis][1] = value;
  }
}

function vertex(index) {
  return [nodes[3 * index], nodes[3 * index + 1], nodes[3 * index + 2]];
}

/** Slices all triangles with the plane z = zLevel and chains segments into curves. */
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

    const extendForward = () => {
      for (;;) {
        const k = key(points[points.length - 1]);
        const next = (adjacency.get(k) ?? []).find((j) => !used[j]);
        if (next === undefined) return;
        used[next] = true;
        const segment = segments[next];
        points.push(key(segment[0]) === k ? segment[1] : segment[0]);
      }
    };

    const extendBackward = () => {
      for (;;) {
        const k = key(points[0]);
        const previous = (adjacency.get(k) ?? []).find((j) => !used[j]);
        if (previous === undefined) return;
        used[previous] = true;
        const segment = segments[previous];
        points.unshift(key(segment[0]) === k ? segment[1] : segment[0]);
      }
    };

    extendForward();
    extendBackward();

    curves.push({ closed: key(points[0]) === key(points[points.length - 1]), points });
  }

  return curves;
}

function polylineLength(points) {
  let total = 0;
  for (let i = 1; i < points.length; i++) {
    total += Math.hypot(points[i][0] - points[i - 1][0], points[i][1] - points[i - 1][1]);
  }
  return total;
}

function polygonArea(points) {
  let sum = 0;
  for (let i = 0; i < points.length - 1; i++) {
    sum += points[i][0] * points[i + 1][1] - points[i + 1][0] * points[i][1];
  }
  return Math.abs(sum / 2);
}

const zMin = bbox.z[0];
const zMax = bbox.z[1];
const sections = [];

for (let level = 0; level < LEVELS; level++) {
  // Avoid edges: 2% .. 98%
  const t = 0.02 + (0.96 * level) / (LEVELS - 1);
  const z = zMin + (zMax - zMin) * t;
  const curves = sliceZ(z).filter((curve) => curve.points.length > 1);

  const measured = curves.map((curve) => {
    const xs = curve.points.map((p) => p[0]);
    const ys = curve.points.map((p) => p[1]);
    return {
      closed: curve.closed,
      points: curve.points.length,
      length_mm: +(polylineLength(curve.points) * MM).toFixed(2),
      area_mm2: curve.closed ? +(polygonArea(curve.points) * 100).toFixed(1) : null,
      x_mm: [Math.round(Math.min(...xs) * MM), Math.round(Math.max(...xs) * MM)],
      y_mm: [Math.round(Math.min(...ys) * MM), Math.round(Math.max(...ys) * MM)],
    };
  });

  sections.push({
    z_mm: +(z * MM).toFixed(2),
    curve_count: curves.length,
    closed_curves: measured.filter((c) => c.closed).length,
    open_curves: measured.filter((c) => !c.closed).length,
    total_length_mm: +measured.reduce((sum, c) => sum + c.length_mm, 0).toFixed(1),
    curves: measured,
  });
}

/** Slices along an arbitrary axis and returns curves in the remaining two axes. */
function sliceAt(axisIndex, value) {
  const other = [0, 1, 2].filter((axis) => axis !== axisIndex);
  const segments = [];
  for (let t = 0; t < triCount; t++) {
    const p = [vertex(tris[3 * t]), vertex(tris[3 * t + 1]), vertex(tris[3 * t + 2])];
    const hits = [];
    for (let e = 0; e < 3; e++) {
      const a = p[e];
      const b = p[(e + 1) % 3];
      const da = a[axisIndex] - value;
      const db = b[axisIndex] - value;
      if ((da > 0 && db < 0) || (da < 0 && db > 0)) {
        const s = da / (da - db);
        hits.push([a[other[0]] + (b[other[0]] - a[other[0]]) * s, a[other[1]] + (b[other[1]] - a[other[1]]) * s]);
      }
    }
    if (hits.length === 2) segments.push(hits);
  }
  return chain(segments);
}

/** Offsets a polyline along its normals. */
function offsetPolyline(points, distance) {
  const offset = [];
  for (let i = 0; i < points.length; i++) {
    const previous = points[Math.max(0, i - 1)];
    const next = points[Math.min(points.length - 1, i + 1)];
    let tx = next[0] - previous[0];
    let ty = next[1] - previous[1];
    const length = Math.hypot(tx, ty) || 1;
    const nx = -ty / length;
    const ny = tx / length;
    offset.push([points[i][0] + nx * distance, points[i][1] + ny * distance]);
  }
  return offset;
}

function mean(points, index) {
  return points.reduce((sum, p) => sum + p[index], 0) / points.length;
}

/** Resamples a polyline to approximately `target` points while preserving endpoints. */
function resample(points, target) {
  const step = Math.max(1, Math.floor(points.length / target));
  const out = [];
  for (let i = 0; i < points.length; i += step) out.push(points[i]);
  if (out[out.length - 1] !== points[points.length - 1]) out.push(points[points.length - 1]);
  return out;
}

const PROFILE_COUNT = Number(getFlag("--profiles") ?? 9);
const THICKNESS_MM = Number(getFlag("--thickness") ?? 2.5);
const profileSections = [];

for (let i = 0; i < PROFILE_COUNT; i++) {
  const t = 0.06 + (0.88 * i) / Math.max(1, PROFILE_COUNT - 1);
  const x = bbox.x[0] + (bbox.x[1] - bbox.x[0]) * t;
  const curves = sliceAt(0, x).filter((curve) => curve.points.length > 10 && polylineLength(curve.points) * MM > 40);
  if (curves.length < 2) continue;

  const dist = (p, q) => Math.hypot(p[0] - q[0], p[1] - q[1]);

  // Outer and inner shell meet at the shell edge: the curves with the
  // closest endpoints form the closed ring together.
  let pairing = null;
  for (let a = 0; a < curves.length; a++) {
    for (let b = a + 1; b < curves.length; b++) {
      for (const reverse of [false, true]) {
        const second = reverse ? curves[b].points.slice().reverse() : curves[b].points;
        const gap =
          dist(curves[a].points[0], second[0]) + dist(curves[a].points[curves[a].points.length - 1], second[second.length - 1]);
        if (!pairing || gap < pairing.gap) pairing = { gap, first: curves[a].points, second };
      }
    }
  }
  if (!pairing || pairing.gap * MM > 25) continue; // Endpoints do not match

  // Outer = smaller mean Y (visor faces -Y)
  const firstIsOuter = mean(pairing.first, 1) <= mean(pairing.second, 1);
  let outer = firstIsOuter ? pairing.first : pairing.second;
  let inner = firstIsOuter ? pairing.second : pairing.first;

  // Denser sampling: thin wall, otherwise coarse polygons self-intersect
  outer = resample(outer, 60);
  inner = resample(inner, 60);

  profileSections.push({
    x_mm: +(x * MM).toFixed(2),
    outer_mm: outer.map((p) => [+(p[0] * MM).toFixed(2), +(p[1] * MM).toFixed(2)]),
    inner_mm: inner.map((p) => [+(p[0] * MM).toFixed(2), +(p[1] * MM).toFixed(2)]),
  });
}

fs.writeFileSync(
  path.join(DIR, "profiles.json"),
  JSON.stringify({ axis: "x", thickness_mm: THICKNESS_MM, sections: profileSections }, null, 2),
);

const summary = {
  mesh: {
    body: meta.source_body,
    triangles: triCount,
    nodes: nodes.length / 3,
    is_closed: meta.is_closed,
  },
  bbox_mm: {
    x: [round(bbox.x[0] * MM), round(bbox.x[1] * MM)],
    y: [round(bbox.y[0] * MM), round(bbox.y[1] * MM)],
    z: [round(bbox.z[0] * MM), round(bbox.z[1] * MM)],
  },
  size_mm: {
    width: round((bbox.x[1] - bbox.x[0]) * MM),
    depth: round((bbox.y[1] - bbox.y[0]) * MM),
    height: round((bbox.z[1] - bbox.z[0]) * MM),
  },
  center_mm: [round(((bbox.x[0] + bbox.x[1]) / 2) * MM), round(((bbox.y[0] + bbox.y[1]) / 2) * MM), round(((bbox.z[0] + bbox.z[1]) / 2) * MM)],
  sections,
};

function round(value, digits = 2) {
  return +value.toFixed(digits);
}

if (AS_JSON) {
  console.log(JSON.stringify(summary, null, 2));
  process.exit(0);
}

console.log(`Mesh: ${summary.mesh.triangles} triangles, ${summary.mesh.nodes} vertices, closed: ${summary.mesh.is_closed}`);
console.log(
  `Bounds mm: ${summary.size_mm.width} wide x ${summary.size_mm.depth} deep x ${summary.size_mm.height} high`,
);
console.log(
  `  x ${summary.bbox_mm.x[0]}..${summary.bbox_mm.x[1]}  y ${summary.bbox_mm.y[0]}..${summary.bbox_mm.y[1]}  z ${summary.bbox_mm.z[0]}..${summary.bbox_mm.z[1]}`,
);
console.log("");
console.log("  z(mm)   Curves   open  Length(mm)  x-range          y-range");
for (const section of sections) {
  const xs = section.curves.length ? `${section.curves[0].x_mm[0]}..${section.curves[0].x_mm[1]}` : "-";
  const allX = section.curves.flatMap((c) => c.x_mm);
  const allY = section.curves.flatMap((c) => c.y_mm);
  const xRange = allX.length ? `${Math.min(...allX)}..${Math.max(...allX)}` : "-";
  const yRange = allY.length ? `${Math.min(...allY)}..${Math.max(...allY)}` : "-";
  console.log(
    `  ${String(section.z_mm).padStart(7)}  ${String(section.curve_count).padStart(6)}  ${String(section.open_curves).padStart(5)}  ${String(section.total_length_mm).padStart(9)}  ${xRange.padEnd(16)} ${yRange}`,
  );
  void xs;
}

fs.writeFileSync(path.join(DIR, "sections.json"), JSON.stringify(summary, null, 2));
console.log(`\nSection data: docs/fusion/sections.json`);
console.log(`Profiles: ${profileSections.length} planes, wall thickness ${THICKNESS_MM} mm -> docs/fusion/profiles.json`);
