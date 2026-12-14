import * as THREE from 'three';

/**
 * Builds high-detail 3D internal electronics mounted inside the moving FacePlate,
 * aligned 1:1 with the Fusion 360 nose-bridge & Mark 8.5 HUD assembly ('Mask with Electronics'):
 * - Dual-bay uC Compartment chassis behind the nose bridge
 * - ESP32-S3-WROOM-1-N16R8 bare module (RF shield seated forward into its Passung,
 *   40 castellated gold pads, meander antenna, exposed 3x3 underside thermal pad)
 * - MPU-92.65 Gyro/Accel IMU breakout board (blue PCB, QFN-24, yellow C106 tantalum
 *   capacitor, SOT-23-5 LDO, 0603 SMD parts, 10 header pads, 2 mounting holes)
 * - Color-coded 3D wiring harnesses (RGBW eyes, HUD SPI, I2C IMU bus, Hinge UART)
 * - Real Fusion 360 Mark 8.5 HUD Tunnel (Tunnel, Mount, ST7789, Fresnel, 45° Combiner, screws)
 *   plus live ST7789 screen, combiner projection & floating hologram plane
 * - Left & Right Eye LED diffuser pods
 */

function createModuleTextures() {
  // 1. ESP32-S3 Matte Black PCB + Meander Antenna
  const pcbCanvas = document.createElement('canvas');
  pcbCanvas.width = 512;
  pcbCanvas.height = 720;
  const ctx = pcbCanvas.getContext('2d');

  ctx.fillStyle = '#0e1116';
  ctx.fillRect(0, 0, 512, 720);

  ctx.strokeStyle = 'rgba(30, 42, 56, 0.55)';
  ctx.lineWidth = 1;
  for (let i = 0; i < 512; i += 24) {
    ctx.beginPath(); ctx.moveTo(i, 0); ctx.lineTo(i, 720); ctx.stroke();
  }
  for (let j = 0; j < 720; j += 24) {
    ctx.beginPath(); ctx.moveTo(0, j); ctx.lineTo(512, j); ctx.stroke();
  }

  // PCB Meander Antenna at top (subtle dark copper trace under black solder mask)
  ctx.strokeStyle = '#3a342e';
  ctx.lineWidth = 18;
  ctx.lineCap = 'square';
  ctx.lineJoin = 'miter';
  ctx.beginPath();
  ctx.moveTo(64, 175);
  ctx.lineTo(64, 46);
  ctx.lineTo(138, 46);
  ctx.lineTo(138, 136);
  ctx.lineTo(206, 136);
  ctx.lineTo(206, 46);
  ctx.lineTo(278, 46);
  ctx.lineTo(278, 136);
  ctx.lineTo(346, 136);
  ctx.lineTo(346, 46);
  ctx.lineTo(420, 46);
  ctx.lineTo(420, 136);
  ctx.lineTo(452, 136);
  ctx.lineTo(452, 54);
  ctx.stroke();

  // Stitching vias & test points below antenna
  ctx.fillStyle = '#d4a64a';
  ctx.beginPath(); ctx.arc(348, 192, 9, 0, Math.PI * 2); ctx.fill();
  ctx.beginPath(); ctx.arc(406, 192, 9, 0, Math.PI * 2); ctx.fill();

  ctx.strokeStyle = 'rgba(235, 245, 255, 0.32)';
  ctx.lineWidth = 2;
  ctx.strokeRect(20, 16, 472, 688);

  ctx.fillStyle = '#c5d4e5';
  ctx.font = 'bold 16px "Cascadia Mono", Consolas, monospace';
  ctx.textAlign = 'center';
  ctx.fillText('ESP32-S3-WROOM-1-N16R8', 256, 260);
  ctx.font = '14px "Cascadia Mono", Consolas, monospace';
  ctx.fillStyle = '#8aa3be';
  ctx.fillText('3.3V · I2C 8/9 · UART 17/18', 256, 676);

  const pcbTex = new THREE.CanvasTexture(pcbCanvas);
  pcbTex.colorSpace = THREE.SRGBColorSpace;
  pcbTex.anisotropy = 8;

  // 2. Brushed Steel RF Shield Can texture (matching IMG_4061.HEIC)
  const shieldCanvas = document.createElement('canvas');
  shieldCanvas.width = 512;
  shieldCanvas.height = 576;
  const sctx = shieldCanvas.getContext('2d');
  const grad = sctx.createLinearGradient(0, 0, 512, 576);
  grad.addColorStop(0, '#c6ccd4');
  grad.addColorStop(0.42, '#e2e7ef');
  grad.addColorStop(0.56, '#b0b7c2');
  grad.addColorStop(1, '#d3d9e2');
  sctx.fillStyle = grad;
  sctx.fillRect(0, 0, 512, 576);

  sctx.strokeStyle = 'rgba(255,255,255,0.09)';
  for (let y = 0; y < 576; y += 3) {
    sctx.beginPath(); sctx.moveTo(0, y); sctx.lineTo(512, y); sctx.stroke();
  }

  sctx.fillStyle = '#252c36';
  sctx.textAlign = 'center';
  sctx.font = 'bold 34px "Bahnschrift", "Segoe UI", sans-serif';
  sctx.fillText('ESP32-S3-N16R8', 256, 148);
  sctx.font = 'bold 42px "Bahnschrift", "Segoe UI", sans-serif';
  sctx.textAlign = 'left';
  sctx.fillText('CE', 58, 224);
  sctx.font = 'bold 26px "Cascadia Mono", Consolas, monospace';
  sctx.textAlign = 'center';
  sctx.fillText('16MB FLASH · 8MB PSRAM', 256, 294);
  sctx.font = '22px "Cascadia Mono", Consolas, monospace';
  sctx.fillText('N16R8', 238, 494);

  // Pin-1 circular vent/index dimple at bottom-left
  sctx.fillStyle = '#181c22';
  sctx.beginPath();
  sctx.arc(72, 488, 18, 0, Math.PI * 2);
  sctx.fill();

  const shieldTex = new THREE.CanvasTexture(shieldCanvas);
  shieldTex.colorSpace = THREE.SRGBColorSpace;
  shieldTex.anisotropy = 8;

  // 3. Royal Blue MPU-92.65 Breakout Board texture (matching IMG_4068.HEIC)
  const mpuCanvas = document.createElement('canvas');
  mpuCanvas.width = 400;
  mpuCanvas.height = 640;
  const mctx = mpuCanvas.getContext('2d');

  mctx.fillStyle = '#104496';
  mctx.fillRect(0, 0, 400, 640);

  // Copper trace sheen under blue solder mask
  mctx.strokeStyle = '#1b5cc0';
  mctx.lineWidth = 4;
  for (let k = 0; k < 10; k++) {
    const py = 54 + k * 59;
    mctx.beginPath();
    mctx.moveTo(64, py);
    mctx.lineTo(148, py);
    mctx.lineTo(196, 330);
    mctx.stroke();
  }

  // White silkscreen pad labels along left edge
  mctx.fillStyle = '#ecf3ff';
  mctx.font = 'bold 20px "Cascadia Mono", Consolas, monospace';
  mctx.textAlign = 'left';
  const mpuPins = ['VCC', 'GND', 'SCL', 'SDA', 'EDA', 'ECL', 'ADD', 'INT', 'NCS', 'FSYNC'];
  mpuPins.forEach((label, idx) => {
    mctx.fillText(label, 84, 61 + idx * 59);
  });

  // Silkscreen board label "MPU-92.65" along right side
  mctx.save();
  mctx.translate(342, 345);
  mctx.rotate(-Math.PI / 2);
  mctx.font = 'bold 24px "Cascadia Mono", Consolas, monospace';
  mctx.textAlign = 'center';
  mctx.fillStyle = '#f2f6ff';
  mctx.fillText('MPU-92.65', 0, 0);
  mctx.restore();

  // White X/Y/Z axis arrows near bottom
  mctx.strokeStyle = '#f2f6ff';
  mctx.lineWidth = 4;
  mctx.beginPath();
  mctx.moveTo(205, 515);
  mctx.lineTo(205, 580);
  mctx.lineTo(268, 580);
  mctx.stroke();
  mctx.fillStyle = '#f2f6ff';
  mctx.font = 'bold 20px "Cascadia Mono", Consolas, monospace';
  mctx.fillText('Y', 184, 530);
  mctx.fillText('X', 256, 566);
  mctx.fillText('Z', 175, 588);

  const mpuTex = new THREE.CanvasTexture(mpuCanvas);
  mpuTex.colorSpace = THREE.SRGBColorSpace;
  mpuTex.anisotropy = 8;

  return { pcbTex, shieldTex, mpuTex };
}

export function buildMaskInternals(hudTexture) {
  const root = new THREE.Group();
  root.name = 'MaskInternals';

  const { pcbTex, shieldTex, mpuTex } = createModuleTextures();

  // =========================================================================
  // 1. Nose-Bridge Dual-Bay Electronics Assembly (exact Fusion Mask:1 coords)
  //    Origin = Fusion uC Compartment center (0, -1, -16) mm -> (0, -0.01173, 0.11937) m
  //    Rotated -10° around X to match Mask:1 tilt along the nose bridge.
  // =========================================================================
  const electronicsBay = new THREE.Group();
  electronicsBay.name = 'NoseBridge_Electronics_Bay';
  electronicsBay.position.set(0, -0.01173, 0.11937);
  electronicsBay.rotation.x = THREE.MathUtils.degToRad(-10);
  root.add(electronicsBay);

  // Dark gunmetal perimeter chassis frame representing uC Compartment (28.1 x 61.3 mm)
  const bayFrameMat = new THREE.MeshStandardMaterial({
    color: '#181e28',
    roughness: 0.52,
    metalness: 0.45,
  });
  const frameDepth = 0.0062;
  const frameOuterW = 0.0281;
  const frameOuterH = 0.0613;
  const wallT = 0.0016;

  const addFrameBar = (w, h, d, x, y, z) => {
    const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), bayFrameMat);
    m.position.set(x, y, z);
    electronicsBay.add(m);
  };
  // Left/right side walls + top/bottom rims + center divider bar between S3 and MPU
  addFrameBar(wallT, frameOuterH, frameDepth, -(frameOuterW - wallT) * 0.5, 0, 0);
  addFrameBar(wallT, frameOuterH, frameDepth, (frameOuterW - wallT) * 0.5, 0, 0);
  addFrameBar(frameOuterW, wallT, frameDepth, 0, (frameOuterH - wallT) * 0.5, 0);
  addFrameBar(frameOuterW, wallT, frameDepth, 0, -(frameOuterH - wallT) * 0.5, 0);
  addFrameBar(frameOuterW - 2 * wallT, 0.0018, 0.0024, 0, -0.0002, 0.0004);

  // 4 corner screw bosses
  const bossGeo = new THREE.CylinderGeometry(0.0022, 0.0022, frameDepth, 16);
  bossGeo.rotateX(Math.PI / 2);
  for (const bx of [-0.01155, 0.01155]) {
    for (const by of [-0.02815, 0.02815]) {
      const boss = new THREE.Mesh(bossGeo, bayFrameMat);
      boss.position.set(bx, by, 0);
      electronicsBay.add(boss);
    }
  }

  // -------------------------------------------------------------------------
  // 1A. ESP32-S3-WROOM-1-N16R8 (18.0 x 25.5 mm, RF shield seated forward +Z)
  // -------------------------------------------------------------------------
  const mcuGroup = new THREE.Group();
  mcuGroup.name = 'ESP32_S3_Assembly';
  mcuGroup.position.set(0, 0.0138, -0.0005);
  electronicsBay.add(mcuGroup);

  const pcbW = 0.018;
  const pcbH = 0.0255;
  const pcbD = 0.0008;

  const pcbMat = new THREE.MeshStandardMaterial({
    map: pcbTex,
    roughness: 0.45,
    metalness: 0.25,
    emissive: new THREE.Color('#002233'),
    emissiveIntensity: 0.0,
  });
  const pcbMesh = new THREE.Mesh(new THREE.BoxGeometry(pcbW, pcbH, pcbD), pcbMat);
  mcuGroup.add(pcbMesh);

  // Brushed Steel RF Shield Can (15.75 x 17.75 x 2.30 mm, facing +Z into Passung)
  const shieldMat = new THREE.MeshStandardMaterial({
    map: shieldTex,
    roughness: 0.24,
    metalness: 0.9,
    emissive: new THREE.Color('#004466'),
    emissiveIntensity: 0.0,
  });
  const shieldMesh = new THREE.Mesh(new THREE.BoxGeometry(0.01575, 0.01775, 0.0023), shieldMat);
  shieldMesh.position.set(0, -0.00275, pcbD * 0.5 + 0.00115);
  mcuGroup.add(shieldMesh);

  // Underside 3x3 exposed gold GND thermal pad (visible from rear 360° orbit!)
  const padMatBase = {
    color: new THREE.Color('#e2b857'),
    metalness: 0.92,
    roughness: 0.22,
    emissive: new THREE.Color('#e2b857'),
    emissiveIntensity: 0.12,
  };
  const thermalPadGeo = new THREE.BoxGeometry(0.0011, 0.0011, 0.00025);
  const thermalPadMat = new THREE.MeshStandardMaterial(padMatBase);
  for (const gx of [-0.00145, 0, 0.00145]) {
    for (const gy of [-0.0042, -0.00275, -0.0013]) {
      const tp = new THREE.Mesh(thermalPadGeo, thermalPadMat);
      tp.position.set(gx, gy, -pcbD * 0.5 - 0.00012);
      mcuGroup.add(tp);
    }
  }

  // 40 Castellated Gold Edge Pads grouped by function
  const padGeo = new THREE.BoxGeometry(0.0012, 0.00075, pcbD + 0.00024);
  const padGroups = {
    eyes: [],  // GPIO 4..7 (left pads 4..7)
    spi: [],   // GPIO 11..14 (bottom pads 19..22)
    imu: [],   // GPIO 8 (left pad 12) + GPIO 9 (bottom pad 17) + MPU SCL/SDA
    uart: [],  // GPIO 17..18 (left pads 10..11)
    other: [],
  };

  const makePad = (parent, x, y, z, rotZ, groupKey, baseColor = '#e2b857', geo = padGeo) => {
    const mat = new THREE.MeshStandardMaterial({
      color: new THREE.Color(baseColor),
      metalness: 0.92,
      roughness: 0.22,
      emissive: new THREE.Color(baseColor),
      emissiveIntensity: 0.1,
    });
    const m = new THREE.Mesh(geo, mat);
    m.position.set(x, y, z);
    m.rotation.z = rotZ;
    parent.add(m);
    padGroups[groupKey].push({ mesh: m, baseColor: new THREE.Color(baseColor) });
  };

  // Left edge (1..14, top to bottom)
  for (let i = 1; i <= 14; i++) {
    const y = 0.00533 - (i - 1) * 0.00127;
    let grp = 'other';
    let col = '#e2b857';
    if (i >= 4 && i <= 7) { grp = 'eyes'; col = '#b366ff'; }
    else if (i === 10 || i === 11) { grp = 'uart'; col = '#ffaa33'; }
    else if (i === 12) { grp = 'imu'; col = '#36ff8f'; }
    else if (i === 13 || i === 14) { grp = 'other'; col = '#3b9eff'; }
    makePad(mcuGroup, -pcbW * 0.5 + 0.00055, y, 0, 0, grp, col);
  }
  // Bottom edge (15..26, left to right)
  for (let i = 15; i <= 26; i++) {
    const x = -0.006985 + (i - 15) * 0.00127;
    let grp = 'other';
    let col = '#e2b857';
    if (i === 17) { grp = 'imu'; col = '#36ff8f'; }
    else if (i >= 19 && i <= 22) { grp = 'spi'; col = '#00e5ff'; }
    makePad(mcuGroup, x, -pcbH * 0.5 + 0.00055, 0, Math.PI / 2, grp, col);
  }
  // Right edge (27..40, bottom to top)
  for (let i = 27; i <= 40; i++) {
    const y = -0.01118 + (i - 27) * 0.00127;
    makePad(mcuGroup, pcbW * 0.5 - 0.00055, y, 0, 0, 'other', '#e2b857');
  }

  // Subtle status LED on S3 module
  const mcuLedMat = new THREE.MeshStandardMaterial({
    color: '#00e5ff',
    emissive: '#00e5ff',
    emissiveIntensity: 1.4,
  });
  const mcuLed = new THREE.Mesh(new THREE.BoxGeometry(0.0012, 0.0009, 0.0005), mcuLedMat);
  mcuLed.position.set(0.0062, 0.0085, pcbD * 0.5 + 0.0003);
  mcuGroup.add(mcuLed);

  // -------------------------------------------------------------------------
  // 1B. MPU-92.65 Gyro/Accel IMU (16.0 x 25.85 x 1.60 mm in lower bay)
  // -------------------------------------------------------------------------
  const mpuGroup = new THREE.Group();
  mpuGroup.name = 'MPU_9265_Assembly';
  mpuGroup.position.set(0, -0.01493, 0.0002);
  electronicsBay.add(mpuGroup);

  const mpuW = 0.016;
  const mpuH = 0.02585;
  const mpuD = 0.0016;

  const mpuPcbMat = new THREE.MeshStandardMaterial({
    map: mpuTex,
    roughness: 0.36,
    metalness: 0.22,
    emissive: new THREE.Color('#092966'),
    emissiveIntensity: 0.0,
  });
  const mpuPcbMesh = new THREE.Mesh(new THREE.BoxGeometry(mpuW, mpuH, mpuD), mpuPcbMat);
  mpuGroup.add(mpuPcbMesh);

  // 10 plated through-hole solder pads (visible from both front X-ray and rear orbit!)
  const mpuPadGeo = new THREE.CylinderGeometry(0.0009, 0.0009, mpuD + 0.00022, 12);
  mpuPadGeo.rotateX(Math.PI / 2);
  for (let k = 0; k < 10; k++) {
    const py = (4.5 - k) * 0.00254;
    let grp = 'other';
    let col = '#d5dde8';
    if (k === 0) col = '#ff4b5c'; // VCC
    else if (k === 2 || k === 3) { grp = 'imu'; col = '#36ff8f'; } // SCL / SDA
    makePad(mpuGroup, -0.0065, py, 0, 0, grp, col, mpuPadGeo);
  }

  // 2 mounting hole silver collars
  const mountRingGeo = new THREE.RingGeometry(0.0015, 0.0021, 18);
  const mountRingMat = new THREE.MeshStandardMaterial({
    color: '#cfd7e2',
    metalness: 0.88,
    roughness: 0.25,
    side: THREE.DoubleSide,
  });
  for (const my of [0.0103, -0.0103]) {
    for (const sz of [mpuD * 0.5 + 0.00008, -mpuD * 0.5 - 0.00008]) {
      const mr = new THREE.Mesh(mountRingGeo, mountRingMat);
      mr.position.set(0.0055, my, sz);
      mpuGroup.add(mr);
    }
  }

  // Detail SMD parts on both front (+Z, for X-ray view) and rear (-Z, authentic interior side)
  const qfnMat = new THREE.MeshStandardMaterial({ color: '#17191d', roughness: 0.45, metalness: 0.15 });
  const tantalMat = new THREE.MeshStandardMaterial({
    color: '#e6ae22',
    roughness: 0.35,
    metalness: 0.12,
    emissive: new THREE.Color('#5a3d00'),
    emissiveIntensity: 0.0,
  });
  for (const dir of [-1, 1]) {
    const surfaceZ = dir * (mpuD * 0.5);
    // QFN-24 IC (3.0 x 3.0 x 0.9 mm)
    const qfn = new THREE.Mesh(new THREE.BoxGeometry(0.003, 0.003, 0.0009), qfnMat);
    qfn.position.set(0.0005, -0.0008, surfaceZ + dir * 0.00045);
    mpuGroup.add(qfn);

    // Yellow C106 Tantalum Capacitor (1.6 x 3.2 x 1.5 mm)
    const c106 = new THREE.Mesh(new THREE.BoxGeometry(0.0016, 0.0032, 0.0015), tantalMat);
    c106.position.set(0.0042, -0.0008, surfaceZ + dir * 0.00075);
    mpuGroup.add(c106);

    // SOT-23-5 3.3V LDO near VCC/GND
    const ldo = new THREE.Mesh(new THREE.BoxGeometry(0.0016, 0.0029, 0.0010), qfnMat);
    ldo.position.set(0.0005, 0.0098, surfaceZ + dir * 0.0005);
    mpuGroup.add(ldo);
  }

  // Highlight halos around ESP32-S3 and MPU-92.65
  const haloMat = new THREE.MeshBasicMaterial({
    color: new THREE.Color('#00e5ff'),
    transparent: true,
    opacity: 0.0,
    side: THREE.DoubleSide,
  });
  const haloMesh = new THREE.Mesh(new THREE.RingGeometry(0.0155, 0.0175, 6), haloMat);
  haloMesh.position.set(0, 0.0138, 0.0036);
  electronicsBay.add(haloMesh);

  const imuHaloMat = new THREE.MeshBasicMaterial({
    color: new THREE.Color('#36ff8f'),
    transparent: true,
    opacity: 0.0,
    side: THREE.DoubleSide,
  });
  const imuHaloMesh = new THREE.Mesh(new THREE.RingGeometry(0.0145, 0.0165, 6), imuHaloMat);
  imuHaloMesh.position.set(0, -0.0149, 0.0036);
  electronicsBay.add(imuHaloMesh);

  // PointLight at nose bridge bay to illuminate surrounding inner faceplate when active
  const mcuLight = new THREE.PointLight('#00e5ff', 0, 0.16, 2);
  mcuLight.position.set(0, -0.012, 0.095);
  root.add(mcuLight);

  // =========================================================================
  // 2. 3D Signal Harness Tubes (Eyes RGBW, HUD SPI, Local I2C IMU, Hinge UART)
  // =========================================================================
  const harnessTraces = [];
  const makeTrace = (points, colorHex, groupKey, radius = 0.00085, parent = root) => {
    const curve = new THREE.CatmullRomCurve3(points.map((p) => new THREE.Vector3(...p)));
    const geo = new THREE.TubeGeometry(curve, 36, radius, 8, false);
    const mat = new THREE.MeshStandardMaterial({
      color: new THREE.Color(colorHex),
      emissive: new THREE.Color(colorHex),
      emissiveIntensity: 0.15,
      roughness: 0.35,
      metalness: 0.5,
      transparent: true,
      opacity: 0.88,
    });
    const mesh = new THREE.Mesh(geo, mat);
    parent.add(mesh);

    const pulseMat = new THREE.MeshBasicMaterial({
      color: new THREE.Color('#ffffff'),
      transparent: true,
      opacity: 0,
    });
    const pulseMesh = new THREE.Mesh(new THREE.SphereGeometry(radius * 2.1, 10, 10), pulseMat);
    parent.add(pulseMesh);

    harnessTraces.push({
      mesh,
      mat,
      pulseMesh,
      pulseMat,
      curve,
      groupKey,
      baseColor: new THREE.Color(colorHex),
    });
  };

  // Eyes RGBW traces (top of nose-bridge bay -> Left & Right Eye LED driver pods)
  makeTrace([[0.006, 0.015, 0.114], [0.014, 0.018, 0.110], [0.019, 0.016, 0.106], [0.020, 0.014, 0.104]], '#a855ff', 'eyes', 0.0009);
  makeTrace([[-0.006, 0.015, 0.114], [-0.014, 0.018, 0.110], [-0.019, 0.016, 0.106], [-0.020, 0.014, 0.104]], '#a855ff', 'eyes', 0.0009);

  // HUD SPI Ribbon trace (top of nose-bridge bay -> real ST7789 1x8 gold pin header)
  makeTrace([[0.004, 0.015, 0.114], [0.002, 0.030, 0.108], [0.000, 0.044, 0.101], [-0.0006, 0.055, 0.095]], '#00e5ff', 'spi', 0.0010);

  // Local I2C IMU bus traces inside electronicsBay (ESP32 GPIO 8/9 -> MPU-92.65 SDA/SCL pads)
  makeTrace(
    [[-0.0086, 0.0052, -0.0011], [-0.0102, -0.0012, -0.0015], [-0.0065, -0.0072, -0.0013], [-0.0065, -0.0086, -0.0009]],
    '#36ff8f',
    'imu',
    0.00055,
    electronicsBay
  );
  makeTrace(
    [[-0.0050, 0.0016, -0.0011], [-0.0088, -0.0022, -0.0015], [-0.0065, -0.0095, -0.0013], [-0.0065, -0.0111, -0.0009]],
    '#36ff8f',
    'imu',
    0.00055,
    electronicsBay
  );

  // Hinge UART + 3.3V Link trace (top of nose-bridge bay -> upper brow hinge toward Main Controller)
  makeTrace([[-0.004, 0.016, 0.114], [-0.022, 0.048, 0.092], [-0.036, 0.084, 0.064], [-0.035, 0.108, 0.035]], '#f5a623', 'uart', 0.00105);

  // =========================================================================
  // 3. Eye LED + AO3400 MOSFET Pods at inner nasal corners of Left & Right Eyes
  // =========================================================================
  const eyePodMat = new THREE.MeshStandardMaterial({
    color: '#111924',
    roughness: 0.45,
    metalness: 0.35,
  });
  const eyeLedMats = [];
  for (const side of [-1, 1]) {
    const pod = new THREE.Group();
    pod.position.set(side * 0.020, 0.014, 0.104);
    const board = new THREE.Mesh(new THREE.BoxGeometry(0.009, 0.006, 0.002), eyePodMat);
    pod.add(board);
    const ledMat = new THREE.MeshStandardMaterial({
      color: '#52d6ff',
      emissive: '#52d6ff',
      emissiveIntensity: 0.2,
    });
    eyeLedMats.push(ledMat);
    const led = new THREE.Mesh(new THREE.BoxGeometry(0.0045, 0.0035, 0.0024), ledMat);
    led.position.set(0, 0, 0.0012);
    pod.add(led);
    root.add(pod);
  }

  // =========================================================================
  // 4. Real Fusion 360 Mark 8.5 HUD Tunnel + Live ST7789 / Combiner / Hologram
  // =========================================================================
  const hudGroup = new THREE.Group();
  hudGroup.name = 'HUD_Optical_Module';
  root.add(hudGroup);

  const hudTunnelContainer = new THREE.Group();
  hudTunnelContainer.name = 'HUD_Tunnel_GLB_Root';
  hudGroup.add(hudTunnelContainer);

  let hudTunnelMat = null;
  let st7789GoldMat = null;
  let combinerRimMat = null;

  function makeHudBasisMatrix(vx, vy, vz) {
    const m = new THREE.Matrix4();
    m.makeBasis(
      new THREE.Vector3(...vx).normalize(),
      new THREE.Vector3(...vy).normalize(),
      new THREE.Vector3(...vz).normalize()
    );
    return new THREE.Quaternion().setFromRotationMatrix(m);
  }

  // Live ST7789 LCD Display Overlay (aligned to Fusion 'TFT Bildfläche 24,91 x 14,86')
  const stScreenMat = new THREE.MeshBasicMaterial({
    map: hudTexture,
    transparent: true,
    opacity: 0.0,
    side: THREE.DoubleSide,
  });
  const stScreen = new THREE.Mesh(new THREE.PlaneGeometry(0.02491, 0.01486), stScreenMat);
  stScreen.position.set(0.00585, 0.04474, 0.08458);
  stScreen.quaternion.copy(makeHudBasisMatrix([0, 0.9848, -0.1736], [0, 0.1736, 0.9848], [1, 0, 0]));
  hudGroup.add(stScreen);

  // Live reflection image on the real 45° Fusion Combiner plate
  const combinerHudMat = new THREE.MeshBasicMaterial({
    map: hudTexture,
    transparent: true,
    opacity: 0.0,
    blending: THREE.AdditiveBlending,
    depthWrite: false,
    side: THREE.DoubleSide,
  });
  const combinerHud = new THREE.Mesh(new THREE.PlaneGeometry(0.025, 0.014), combinerHudMat);
  combinerHud.position.set(0.03895, 0.01477 - 0.0007 * 0.5736, 0.08906 + 0.0007 * 0.8192);
  combinerHud.quaternion.copy(makeHudBasisMatrix([1, 0, 0], [0, 0.8192, 0.5736], [0, -0.5736, 0.8192]));
  hudGroup.add(combinerHud);

  // Holographic Floating Mark-46 Projection Plane in front of the real Combiner
  const holoMat = new THREE.MeshBasicMaterial({
    map: hudTexture,
    transparent: true,
    opacity: 0.0,
    blending: THREE.AdditiveBlending,
    depthWrite: false,
    side: THREE.DoubleSide,
  });
  const holoPlane = new THREE.Mesh(new THREE.PlaneGeometry(0.048, 0.027), holoMat);
  holoPlane.position.set(0.039, 0.015, 0.104);
  hudGroup.add(holoPlane);

  // Cyan HUD PointLight illuminating Fresnel lens, tunnel interior & combiner
  const hudLight = new THREE.PointLight('#00e5ff', 0, 0.15, 2);
  hudLight.position.set(0.036, 0.020, 0.082);
  root.add(hudLight);

  function attachHudTunnel(gltfScene) {
    hudTunnelContainer.clear();

    hudTunnelMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#1b212c'),
      roughness: 0.56,
      metalness: 0.22,
      emissive: new THREE.Color('#00445c'),
      emissiveIntensity: 0.0,
    });
    const mountMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#232c3d'),
      roughness: 0.52,
      metalness: 0.24,
    });
    const fresnelMat = new THREE.MeshPhysicalMaterial({
      color: new THREE.Color('#a8ecff'),
      roughness: 0.06,
      metalness: 0.1,
      transparent: true,
      opacity: 0.28,
      depthWrite: false,
      side: THREE.DoubleSide,
    });
    const combinerMat = new THREE.MeshPhysicalMaterial({
      color: new THREE.Color('#9ceeff'),
      roughness: 0.04,
      metalness: 0.18,
      transparent: true,
      opacity: 0.16,
      depthWrite: false,
      side: THREE.DoubleSide,
    });
    const screwMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#ccd4de'),
      metalness: 0.90,
      roughness: 0.26,
    });
    const insertMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#d8a44a'),
      metalness: 0.88,
      roughness: 0.30,
    });
    const stPcbMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#153f7f'),
      roughness: 0.38,
      metalness: 0.25,
    });
    st7789GoldMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#e4ba59'),
      metalness: 0.92,
      roughness: 0.22,
      emissive: new THREE.Color('#00e5ff'),
      emissiveIntensity: 0.0,
    });
    const stSolderMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#d2dae4'),
      metalness: 0.88,
      roughness: 0.25,
    });
    const stBlackMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#14181f'),
      roughness: 0.50,
      metalness: 0.15,
    });
    const stFpcMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#c87b26'),
      roughness: 0.30,
      metalness: 0.45,
    });
    const stCeramicMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#ba925c'),
      roughness: 0.42,
      metalness: 0.15,
    });
    const stGlassMat = new THREE.MeshStandardMaterial({
      color: new THREE.Color('#050a10'),
      roughness: 0.12,
      metalness: 0.10,
    });

    const matByGroup = {
      HUD_Tunnel: hudTunnelMat,
      HUD_Tunnel_Mount: mountMat,
      Fresnel_Linse: fresnelMat,
      Combiner: combinerMat,
      Hardware_Screws: screwMat,
      Hardware_Inserts: insertMat,
      ST7789_PCB: stPcbMat,
      ST7789_Gold: st7789GoldMat,
      ST7789_Solder: stSolderMat,
      ST7789_Black: stBlackMat,
      ST7789_FPC: stFpcMat,
      ST7789_Ceramic: stCeramicMat,
      ST7789_Screen: stGlassMat,
    };

    gltfScene.traverse((obj) => {
      if (!obj.isMesh) return;
      obj.castShadow = true;
      obj.receiveShadow = true;
      const key = obj.name || (obj.parent && obj.parent.name) || '';
      if (matByGroup[key]) {
        obj.material = matByGroup[key];
      }
      if (key === 'Combiner') {
        const edgesGeo = new THREE.EdgesGeometry(obj.geometry, 25);
        combinerRimMat = new THREE.LineBasicMaterial({
          color: '#00e5ff',
          transparent: true,
          opacity: 0.25,
        });
        obj.add(new THREE.LineSegments(edgesGeo, combinerRimMat));
      }
    });

    hudTunnelContainer.add(gltfScene);
  }

  // =========================================================================
  // Update helper driven each frame by main.js
  // =========================================================================
  function update({
    timeSec,
    mcuHighlight = 0,
    activePinGroup = 'all',
    hudPower = 0,
    povWeight = 0,
    eyeGlowColor = new THREE.Color('#52d6ff'),
    eyeIntensity = 0,
  }) {
    const imuActive = activePinGroup === 'all' || activePinGroup === 'imu';
    const spiActive = activePinGroup === 'all' || activePinGroup === 'spi';
    const s3Active = activePinGroup !== 'imu';

    pcbMat.emissiveIntensity = mcuHighlight * (s3Active ? 0.3 : 0.1);
    shieldMat.emissiveIntensity = mcuHighlight * (s3Active ? 0.12 : 0.03);
    mpuPcbMat.emissiveIntensity = mcuHighlight * (imuActive ? 0.45 : 0.08);
    tantalMat.emissiveIntensity = mcuHighlight * (imuActive ? 0.35 : 0.0);

    haloMat.opacity = mcuHighlight * (s3Active ? 0.32 + 0.12 * Math.sin(timeSec * 3.0) : 0.08);
    haloMesh.rotation.z = timeSec * 0.45;
    imuHaloMat.opacity = mcuHighlight * (imuActive ? 0.34 + 0.12 * Math.cos(timeSec * 3.0) : 0.06);
    imuHaloMesh.rotation.z = -timeSec * 0.45;

    mcuLight.intensity = mcuHighlight * 0.06;
    mcuLedMat.emissiveIntensity = 0.7 + 0.6 * Math.abs(Math.sin(timeSec * 3.0));

    if (hudTunnelMat) {
      hudTunnelMat.emissiveIntensity = hudPower * 0.14;
    }
    if (st7789GoldMat) {
      st7789GoldMat.emissiveIntensity = mcuHighlight * (spiActive ? 0.55 : 0.05);
    }

    // Pin group selective highlight
    for (const [grp, pads] of Object.entries(padGroups)) {
      const match = activePinGroup === 'all' || activePinGroup === grp;
      const boost = mcuHighlight * (match ? 1.7 : 0.08);
      for (const p of pads) {
        p.mesh.material.emissiveIntensity = 0.08 + boost;
      }
    }

    // Trace illumination + animated light pulses
    harnessTraces.forEach((tr, idx) => {
      const match = activePinGroup === 'all' || activePinGroup === tr.groupKey;
      const activeFactor = mcuHighlight * (match ? 1.0 : 0.12);
      tr.mat.emissiveIntensity = 0.1 + activeFactor * 1.4;
      tr.mat.opacity = 0.45 + 0.4 * (match ? Math.max(mcuHighlight, 0.35) : 0.15);

      if (activeFactor > 0.15) {
        const u = (timeSec * 0.55 + idx * 0.23) % 1.0;
        const pos = tr.curve.getPointAt(u);
        tr.pulseMesh.position.copy(pos);
        tr.pulseMat.opacity = activeFactor;
      } else {
        tr.pulseMat.opacity = 0;
      }
    });

    // Eye LED pods sync
    for (const lm of eyeLedMats) {
      lm.color.copy(eyeGlowColor);
      lm.emissive.copy(eyeGlowColor);
      lm.emissiveIntensity = 0.15 + eyeIntensity * 3.5;
    }

    // HUD Optical Module deployment & hologram brightness
    stScreenMat.opacity = 0.18 + hudPower * 0.82;
    combinerHudMat.opacity = hudPower * 0.65 * (1 - povWeight);
    holoMat.opacity = hudPower * (povWeight > 0.5 ? 0.94 : 0.84);
    if (combinerRimMat) {
      combinerRimMat.opacity = 0.16 + hudPower * 0.42;
    }
    hudLight.intensity = hudPower * 0.18;

    const isPov = povWeight > 0.5;
    if (holoMat.depthTest === isPov) {
      holoMat.depthTest = !isPov;
    }
    if (isPov) {
      // Collimated HUD image facing wearer (-Z) inside the combiner window
      holoPlane.rotation.y = Math.PI;
      holoPlane.scale.set(0.68, 0.68, 1);
      holoPlane.position.set(0.0385, 0.014, 0.088);
      holoPlane.renderOrder = 20;
    } else {
      holoPlane.rotation.y = 0;
      holoPlane.scale.set(1, 1, 1);
      holoPlane.position.set(0.039, 0.015, 0.098 + hudPower * 0.016);
      holoPlane.renderOrder = 0;
    }
  }

  return { root, electronicsBay, mcuGroup, mpuGroup, hudGroup, attachHudTunnel, update };
}
