// Live 1:1 Canvas recreation of src/mask/hud/hud_ui.cpp (Mark-46 Civil War HUD, 240x135 logical)
const COLORS = {
  cyan: '#00E5FF',
  cyanDim: '#00B4D8',
  blue: '#0044AA',
  blueDim: '#00336B',
  crimson: '#D50000',
  red: '#FF1A1A',
  white: '#FFFFFF',
};

function wideHexPoints(cx, cy, rx, ry) {
  const cos60 = 0.86602540378444;
  return [
    [cx, cy - ry],
    [cx + Math.round(rx * cos60), cy - Math.round(ry / 2)],
    [cx + Math.round(rx * cos60), cy + Math.round(ry / 2)],
    [cx, cy + ry],
    [cx - Math.round(rx * cos60), cy + Math.round(ry / 2)],
    [cx - Math.round(rx * cos60), cy - Math.round(ry / 2)],
  ];
}

function strokePoly(ctx, pts, color, width = 1) {
  ctx.beginPath();
  ctx.moveTo(pts[0][0], pts[0][1]);
  for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i][0], pts[i][1]);
  ctx.closePath();
  ctx.strokeStyle = color;
  ctx.lineWidth = width;
  ctx.stroke();
}

function drawLine(ctx, x1, y1, x2, y2, color, width = 1) {
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.strokeStyle = color;
  ctx.lineWidth = width;
  ctx.stroke();
}

function drawHexIcon(ctx, cx, cy, r, outline, symbol, symbolId) {
  strokePoly(ctx, wideHexPoints(cx, cy, r, r), outline, 1);
  if (symbolId === 0) {
    drawLine(ctx, cx, cy - r / 2, cx, cy - r / 4, symbol, 1);
    drawLine(ctx, cx - r / 2, cy + r / 3, cx + r / 2, cy + r / 3, symbol, 1);
  } else if (symbolId === 1) {
    drawLine(ctx, cx - r / 2, cy, cx + r / 2, cy, symbol, 1);
    drawLine(ctx, cx, cy - r / 2, cx, cy + r / 2, symbol, 1);
  } else if (symbolId === 2) {
    drawLine(ctx, cx, cy - r / 2, cx, cy, symbol, 1);
    drawLine(ctx, cx, cy + r / 3, cx, cy + r / 3 + 1.5, symbol, 1);
  } else {
    for (let k = 0; k < 3; k++) {
      const sx = cx - r / 2 + k * (r / 2);
      drawLine(ctx, sx, cy, sx + 2, cy, symbol, 1);
    }
  }
}

export class Mark46HudRenderer {
  constructor(canvas, transparentBg = false) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d');
    this.transparentBg = transparentBg;
    this.smX = 0;
    this.smY = 0;
    this.leftBar = 50;
    this.rightBar = 60;
    this.lastBarTick = 0;
    this.targetLeft = 65;
    this.distanceMm = 1250;
    this.yawRate = 0;
    this.pitchRate = 0;
  }

  update(nowMs, pointerNormX = 0, pointerNormY = 0, active = true) {
    // Distance LIDAR sweep (matching main.cpp: 1250 + 750 * sin(t / 250))
    this.distanceMm = Math.round(1250 + 750 * Math.sin(nowMs / 250));

    // Gyro rate: combine organic idle sweep + pointer steering
    const idleYaw = Math.sin(nowMs / 500) * 18;
    const idlePitch = Math.sin(nowMs / 830) * 12;
    this.yawRate = idleYaw + pointerNormX * 42;
    this.pitchRate = idlePitch + pointerNormY * 30;

    // Parallax EMA (exact 0.8 / 0.2 from hud_ui.cpp)
    const tgtX = Math.max(-15, Math.min(15, -this.yawRate * 0.30));
    const tgtY = Math.max(-10, Math.min(10, -this.pitchRate * 0.30));
    this.smX = this.smX * 0.8 + tgtX * 0.2;
    this.smY = this.smY * 0.8 + tgtY * 0.2;

    if (nowMs - this.lastBarTick > 110) {
      this.lastBarTick = nowMs;
      this.targetLeft = 28 + Math.random() * 68;
    }
    this.leftBar += (this.targetLeft - this.leftBar) * 0.22;
    const targetRight = (this.distanceMm / 2000) * 100;
    this.rightBar += (targetRight - this.rightBar) * 0.25;

    this.draw(active, nowMs);
  }

  draw(active = true, nowMs = 0) {
    const { ctx, canvas } = this;
    const scaleX = canvas.width / 240;
    const scaleY = canvas.height / 135;

    ctx.save();
    ctx.clearRect(0, 0, canvas.width, canvas.height);

    if (!this.transparentBg) {
      ctx.fillStyle = '#020509';
      ctx.fillRect(0, 0, canvas.width, canvas.height);
    }

    if (!active) {
      ctx.restore();
      return;
    }

    ctx.scale(scaleX, scaleY);
    ctx.lineCap = 'butt';
    ctx.lineJoin = 'miter';

    // Subtle holographic scanlines
    ctx.fillStyle = 'rgba(0, 229, 255, 0.025)';
    for (let y = 0; y < 135; y += 3) {
      ctx.fillRect(0, y, 240, 1);
    }

    // 1. Reticle group (parallax container 96x70 centered at 120,67)
    const homeX = 120 - 48;
    const homeY = 67 - 32 - 1;
    const rx = homeX + Math.round(this.smX);
    const ry = homeY + Math.round(this.smY);
    const lx = 48;
    const ly = 32;

    ctx.save();
    ctx.translate(rx, ry);

    // Outer wide crimson hex (rx=32, ry=18, 2px)
    const outerVerts = wideHexPoints(lx, ly, 32, 18);
    strokePoly(ctx, outerVerts, COLORS.crimson, 2);

    // Inner cyan hex (rx=19, ry=11, 1px)
    strokePoly(ctx, wideHexPoints(lx, ly, 19, 11), COLORS.cyan, 1);

    // Inward arrows at 6 outer vertices
    for (const [vx, vy] of outerVerts) {
      const dx = lx - vx;
      const dy = ly - vy;
      const mag = Math.hypot(dx, dy) || 1;
      drawLine(ctx, vx, vy, vx + (dx / mag) * 5, vy + (dy / mag) * 5, COLORS.cyan, 1);
    }

    // Dashed horizontal datum ticks
    drawLine(ctx, 4, ly, 12, ly, COLORS.cyanDim, 1);
    drawLine(ctx, 15, ly, 19, ly, COLORS.cyanDim, 1);
    drawLine(ctx, 77, ly, 81, ly, COLORS.cyanDim, 1);
    drawLine(ctx, 84, ly, 92, ly, COLORS.cyanDim, 1);

    // White gapped crosshair
    const gap = 4;
    const arm = 9;
    drawLine(ctx, lx, ly - gap - arm, lx, ly - gap, COLORS.white, 1.5);
    drawLine(ctx, lx, ly + gap, lx, ly + gap + arm, COLORS.white, 1.5);
    drawLine(ctx, lx - gap - arm, ly, lx - gap, ly, COLORS.white, 1.5);
    drawLine(ctx, lx + gap, ly, lx + gap + arm, ly, COLORS.white, 1.5);

    // Crimson lock brackets
    const brackets = [
      [2, 2, 10, 2], [2, 2, 2, 10],
      [94, 2, 86, 2], [94, 2, 94, 10],
      [2, 68, 10, 68], [2, 68, 2, 60],
      [94, 68, 86, 68], [94, 68, 94, 60],
    ];
    for (const [x1, y1, x2, y2] of brackets) drawLine(ctx, x1, y1, x2, y2, COLORS.red, 1.5);

    // Distance readout
    ctx.fillStyle = COLORS.white;
    ctx.font = 'bold 10.5px "Cascadia Mono", Consolas, monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    ctx.fillText(`${this.distanceMm} mm`, lx, ly + 22);

    ctx.restore();

    // 2. Hex cluster bottom-left
    const r = 7;
    const baseY = 122;
    const topY = baseY - 16;
    drawHexIcon(ctx, 48, topY, r, COLORS.blue, COLORS.cyan, 0);
    drawHexIcon(ctx, 64, topY, r, COLORS.blue, COLORS.cyan, 1);
    drawHexIcon(ctx, 44, baseY, r, COLORS.blue, COLORS.cyan, 3);
    drawHexIcon(ctx, 60, baseY, r, COLORS.red, COLORS.red, 2);
    drawHexIcon(ctx, 76, baseY, r, COLORS.blue, COLORS.cyan, 4);

    // 3. Right scan hexes (pulse subtly)
    const scanPulse = 0.7 + 0.3 * Math.sin(nowMs / 350);
    ctx.save();
    ctx.globalAlpha = scanPulse;
    strokePoly(ctx, wideHexPoints(216, 32, 6, 6), COLORS.blue, 1);
    strokePoly(ctx, wideHexPoints(216, 48, 6, 6), COLORS.cyan, 1);
    drawLine(ctx, 213, 55, 219, 55, COLORS.blueDim, 1);
    ctx.restore();

    // 4. Flank bars + tick scales
    const flankH = 88;
    const flankTop = (135 - flankH) / 2;
    const drawFlank = (x, isRight, pct) => {
      ctx.strokeStyle = isRight ? COLORS.crimson : COLORS.blue;
      ctx.lineWidth = 1;
      ctx.strokeRect(x + 0.5, flankTop + 0.5, 5, flankH - 1);

      const fillH = Math.max(2, ((flankH - 4) * Math.max(0, Math.min(100, pct))) / 100);
      ctx.fillStyle = isRight ? COLORS.red : COLORS.cyan;
      ctx.fillRect(x + 2, flankTop + flankH - 2 - fillH, 2, fillH);

      const gapY = flankH / 8;
      for (let i = 0; i < 9; i++) {
        const len = i % 2 === 0 ? 4 : 2;
        const ty = flankTop + i * gapY;
        if (isRight) drawLine(ctx, 235, ty, 235 + len, ty, COLORS.blueDim, 1);
        else drawLine(ctx, 0, ty, len, ty, COLORS.blueDim, 1);
      }
    };
    drawFlank(6, false, this.leftBar);
    drawFlank(240 - 6 - 6, true, this.rightBar);

    // 5. Micro telemetry labels
    ctx.font = 'bold 7.5px "Cascadia Mono", Consolas, monospace';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillStyle = COLORS.cyan;
    ctx.fillText('SYS.ACTV', 4, 2);
    ctx.fillStyle = COLORS.red;
    ctx.fillText('TRGT.LCK // 0xFA31', 4, 13);

    ctx.textAlign = 'right';
    ctx.fillStyle = COLORS.cyan;
    ctx.fillText('XYZ: 48.2, 11.5', 236, 2);
    ctx.fillStyle = COLORS.cyanDim;
    ctx.fillText('PWR 98%', 236, 13);

    ctx.textBaseline = 'bottom';
    ctx.fillStyle = COLORS.cyan;
    ctx.fillText('LINK OK', 236, 133);

    ctx.restore();
  }
}
