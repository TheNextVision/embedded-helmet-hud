import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { DRACOLoader } from 'three/addons/loaders/DRACOLoader.js';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

import { Mark46HudRenderer } from './hud_canvas.js';
import { buildMaskInternals } from './internals.js';

// Authentic eye startup sequence from web/eyes.json (780ms)
const STARTUP_FRAMES = [
  [0, 0],
  [70, 1],
  [130, 0.08],
  [210, 0.92],
  [290, 0.04],
  [380, 1],
  [780, 1],
];

const EYE_PRESETS = {
  ice: { color: new THREE.Color('#57d4ff') },
  white: { color: new THREE.Color('#edf7ff') },
  red: { color: new THREE.Color('#ff2238') },
  ota: { color: new THREE.Color('#32ff8a') },
};

// =========================================================================
// Copy / localisation — English is the default layout, German is complete.
// =========================================================================
const I18N = {
  en: {
    'meta.title': 'MARK · Iron Man Helmet & HUD',
    'brand.sub': '3D SCULPT · DUAL ESP32',
    'loader.label': 'LOADING HELMET',
    'loader.detail': 'Blender geometry & PBR textures …',
    'loader.ready': 'Systems ready.',
    'loader.progress': 'Loading 3D geometry ({mb} MB) … {pct}%',
    'loader.error': 'Failed to load assets/helmet.glb',
    'nav.overview': '01 Overview',
    'nav.eyes': '02 Eyes',
    'nav.faceplate': '03 Faceplate',
    'nav.electronics': '04 Electronics',
    'nav.hud': '05 HUD',
    'nav.system': '06 System',
    'btn.xray': 'X-ray',
    'btn.xray.title': 'X-ray view of the shell',
    'btn.pov': 'Helmet POV',
    'btn.pov.title': 'Inside-the-helmet HUD view',
    'btn.orbit': '360° Inspect',
    'btn.orbit.title': 'Free 360° camera',
    'tele.eyes': 'EYES',
    'tele.face': 'FACEPLATE',
    'tele.off': 'OFF',
    'tele.closed': 'CLOSED',
    'tele.open': 'OPEN',
    'tele.moving': 'MOVING {pct}%',
    'tele.active': 'ACTIVE · S3 + IMU',
    'tele.projected': 'HOLOGRAM PROJECTED',
    'hero.tag': '01 / OVERVIEW',
    'hero.sub': 'MARK 46 INSPIRED',
    'hero.h1a': 'Iron Man helmet.',
    'hero.h1b': 'Sculpt → HUD.',
    'hero.lead': 'Hand-sculpted, printed and motorised — faceplate, RGBW eyes, beam-splitter HUD.',
    'spec.model.k': '3D MODEL',
    'spec.model.v': 'Blender custom mesh',
    'spec.model.s': '6 assemblies',
    'spec.mcu.k': 'CONTROLLER',
    'spec.mcu.s': '16 MB flash · 8 MB PSRAM · I²C IMU',
    'spec.optics.k': 'OPTICS',
    'spec.optics.s': 'Mark 8.5 tunnel · Fresnel · 45° combiner',
    'spec.eyes.k': 'EYES',
    'spec.eyes.v': 'RGB + white',
    'spec.eyes.s': '5 kHz · gamma 2.0',
    'hero.cta': 'Start exploring',
    'hero.hint': 'or just scroll',
    'eyes.tag': '02 / EYES',
    'eyes.sub': 'LEDC · 4 CHANNELS',
    'eyes.h2a': 'Eyes on.',
    'eyes.h2b': 'RGBW in 780 ms.',
    'eyes.body': '<strong>780 ms</strong> of flicker, then steady RGBW light.',
    'eyes.panel': 'EYE COLOUR',
    'eyes.flicker': '⚡ Flicker',
    'eyes.brightness': 'BRIGHTNESS',
    'eyes.driver': 'Driver',
    'eye.ice': 'Ice blue',
    'eye.white': 'White',
    'eye.red': 'Red',
    'eye.green': 'Green',
    'face.tag': '03 / MECHANICS',
    'face.sub': 'FACEPLATE LIFT',
    'face.h2a': 'The mask lifts.',
    'face.h2b': 'The light dies.',
    'face.body': 'Clears the seam, then swings over the brow — eyes off.',
    'face.panel': 'KINEMATICS',
    'face.opening': 'OPENING',
    'face.open': 'Open ↗',
    'face.close': 'Close ↙',
    'face.drive': 'Drive',
    'face.drive.v': 'Servos over hinge UART',
    'mcu.tag': '04 / ELECTRONICS',
    'mcu.h2a': 'S3 & IMU sit',
    'mcu.h2b': 'behind the nose bridge.',
    'mcu.body': 'In the moving faceplate’s dual-bay pocket: bare ESP32-S3 (shield seated forward) above the MPU-92.65 gyro/accel sensor via local I²C — only UART, 3.3 V and GND cross the hinge.',
    'mcu.panel': 'PIN GROUPS',
    'mcu.all': 'All rails',
    'mcu.eyes': 'Eyes 4–7',
    'mcu.spi': 'SPI 11–14',
    'mcu.imu': 'I²C IMU 8/9',
    'mcu.uart': 'UART 17/18',
    'pin.all': '<strong>ESP32-S3-N16R8 + MPU-92.65</strong> · 240 MHz · 16 MB flash · 8 MB PSRAM · I²C IMU.',
    'pin.eyes': '<strong>Eyes 4–7</strong> · 4 signals (R/G/B/W) · 5 kHz LEDC · 8× AO3400.',
    'pin.spi': '<strong>HUD SPI 11–14</strong> · MOSI 11 · SCLK 12 · DC 13 · RST 14 · 40 MHz.',
    'pin.imu': '<strong>MPU-92.65 IMU · I²C 8/9</strong> · SDA GPIO 8 · SCL GPIO 9 · 0x68 (local in bay).',
    'pin.uart': '<strong>Hinge UART 17/18</strong> · TX 17 · RX 18 · only UART, 3.3 V and GND cross the hinge.',
    'hud.tag': '05 / HUD',
    'hud.sub': 'MARK 8.5 TUNNEL · FRESNEL',
    'hud.h2a': 'Mark 46 HUD',
    'hud.h2b': 'on beam splitter.',
    'hud.body': 'ST7789 240 × 135 inside the Mark 8.5 tunnel — through the Fresnel lens onto the 45° half-mirror combiner.',
    'hud.live': 'LIVE PARALLAX',
    'hud.engine': 'UI engine',
    'hud.optics': 'Optics',
    'hud.optics.v': 'Mark 8.5 Tunnel · Fresnel · 45° Combiner',
    'hud.parallax': 'Parallax',
    'hud.povCta': 'Inside Helmet POV ↗',
    'pov.title': 'IN-HELMET HUD POV',
    'pov.hint': 'Move mouse for head parallax',
    'arch.tag': '06 / SYSTEM',
    'arch.sub': 'TWO CONTROLLERS',
    'arch.h2a': 'Two controllers.',
    'arch.h2b': 'One helmet.',
    'arch.mask.badge': 'FACEPLATE',
    'arch.mask.title': 'Mask controller',
    'arch.mask.l1': 'ESP32-S3 · Mark 46 HUD · MPU-92.65',
    'arch.mask.l2': 'RGBW eyes · OTA AP · nose-bridge bay',
    'arch.link': 'UART · 3.3 V',
    'arch.main.badge': 'SHELL',
    'arch.main.title': 'Main controller',
    'arch.main.l1': 'Servos · limit switches',
    'arch.main.l2': 'ToF · battery · state',
    'arch.cta': 'Inspect in 360°',
    'arch.top': '↑ Back to top',
    'orbit.title': '360° INSPECTION',
    'orbit.hint': 'Drag · Wheel · Right click',
    'orbit.eyes': 'Eyes',
    'orbit.mask': 'Mask',
    'orbit.hud': 'HUD',
    'orbit.exit': 'Back ✕',
  },
  de: {
    'meta.title': 'MARK · Iron Man Helm & HUD',
    'brand.sub': '3D SCULPT · DUAL ESP32',
    'loader.label': 'LADE HELMMODELL',
    'loader.detail': 'Blender-Geometrie & PBR-Texturen …',
    'loader.ready': 'Systeme bereit.',
    'loader.progress': 'Lade 3D-Geometrie ({mb} MB) … {pct}%',
    'loader.error': 'Fehler beim Laden von assets/helmet.glb',
    'nav.overview': '01 Überblick',
    'nav.eyes': '02 Augen',
    'nav.faceplate': '03 Faceplate',
    'nav.electronics': '04 Elektronik',
    'nav.hud': '05 HUD',
    'nav.system': '06 System',
    'btn.xray': 'Röntgen',
    'btn.xray.title': 'Röntgenansicht der Helmschale',
    'btn.pov': 'Helm-Sicht',
    'btn.pov.title': 'HUD-Ansicht aus dem Helm heraus',
    'btn.orbit': '360° Inspektion',
    'btn.orbit.title': 'Freie 360°-Kamerasteuerung',
    'tele.eyes': 'AUGEN',
    'tele.face': 'FACEPLATE',
    'tele.off': 'AUS',
    'tele.closed': 'GESCHLOSSEN',
    'tele.open': 'GEÖFFNET',
    'tele.moving': 'BEWEGUNG {pct}%',
    'tele.active': 'AKTIV · S3 + IMU',
    'tele.projected': 'HOLOGRAMM PROJIZIERT',
    'hero.tag': '01 / ÜBERBLICK',
    'hero.sub': 'MARK-46 INSPIRIERT',
    'hero.h1a': 'Iron Man Helm.',
    'hero.h1b': 'Vom Sculpt → HUD.',
    'hero.lead': 'Selbst modelliert, gedruckt, motorisiert — Faceplate, RGBW-Augen, Beam-Splitter-HUD.',
    'spec.model.k': '3D-MODELL',
    'spec.model.v': 'Blender Custom Mesh',
    'spec.model.s': '6 Baugruppen',
    'spec.mcu.k': 'MASK CONTROLLER',
    'spec.mcu.s': '16 MB Flash · 8 MB PSRAM · I²C-IMU',
    'spec.optics.k': 'OPTIK',
    'spec.optics.s': 'Mark-8.5-Tunnel · Fresnel · 45°-Combiner',
    'spec.eyes.k': 'AUGEN',
    'spec.eyes.v': 'RGB + Weiß',
    'spec.eyes.s': '5 kHz · Gamma 2.0',
    'hero.cta': 'Erkundung starten',
    'hero.hint': 'oder einfach scrollen',
    'eyes.tag': '02 / AUGEN',
    'eyes.sub': 'LEDC · 4 KANÄLE',
    'eyes.h2a': 'Einschaltflackern.',
    'eyes.h2b': 'Dann RGBW-Licht.',
    'eyes.body': '<strong>780 ms</strong> Flackern, dann ruhiges RGBW-Licht.',
    'eyes.panel': 'AUGENFARBE',
    'eyes.flicker': '⚡ Flackern',
    'eyes.brightness': 'HELLIGKEIT',
    'eyes.driver': 'Treiber',
    'eye.ice': 'Eisblau',
    'eye.white': 'Weiß',
    'eye.red': 'Rot',
    'eye.green': 'Grün',
    'face.tag': '03 / MECHANIK',
    'face.sub': 'FACEPLATE LIFT',
    'face.h2a': 'Die Maske fährt hoch.',
    'face.h2b': 'Das Licht erlischt.',
    'face.body': 'Erst aus der Passung, dann über die Stirn — Augen aus.',
    'face.panel': 'KINEMATIK',
    'face.opening': 'ÖFFNUNGSGRAD',
    'face.open': 'Öffnen ↗',
    'face.close': 'Schließen ↙',
    'face.drive': 'Antrieb',
    'face.drive.v': 'Servos über Scharnier-UART',
    'mcu.tag': '04 / ELEKTRONIK',
    'mcu.h2a': 'S3 & IMU sitzen',
    'mcu.h2b': 'hinter dem Nasensteg.',
    'mcu.body': 'In der Doppel-Passung der bewegten Faceplate: der nackte ESP32-S3 (Shielding Cover nach vorne in die Passung) über dem MPU-92.65 Gyro/Accel per lokalem I²C — nur UART, 3,3 V und GND laufen durchs Scharnier.',
    'mcu.panel': 'PIN-GRUPPEN',
    'mcu.all': 'Alle Bahnen',
    'mcu.eyes': 'Augen 4–7',
    'mcu.spi': 'SPI 11–14',
    'mcu.imu': 'I²C IMU 8/9',
    'mcu.uart': 'UART 17/18',
    'pin.all': '<strong>ESP32-S3-N16R8 + MPU-92.65</strong> · 240 MHz · 16 MB Flash · 8 MB PSRAM · I²C-IMU.',
    'pin.eyes': '<strong>Augen 4–7</strong> · 4 Signale (R/G/B/W) · 5 kHz LEDC · 8× AO3400.',
    'pin.spi': '<strong>HUD SPI 11–14</strong> · MOSI 11 · SCLK 12 · DC 13 · RST 14 · 40 MHz.',
    'pin.imu': '<strong>MPU-92.65 IMU · I²C 8/9</strong> · SDA GPIO 8 · SCL GPIO 9 · 0x68 (direkt im Fach).',
    'pin.uart': '<strong>Scharnier-UART 17/18</strong> · TX 17 · RX 18 · nur UART, 3,3 V & GND durchs Scharnier.',
    'hud.tag': '05 / HUD',
    'hud.sub': 'MARK-8.5-TUNNEL · FRESNEL',
    'hud.h2a': 'Mark-46 HUD',
    'hud.h2b': 'auf Beam-Splitter.',
    'hud.body': 'ST7789 240 × 135 im Mark-8.5-Tunnel — über Fresnel-Linse auf den 45°-Beam-Splitter-Combiner.',
    'hud.live': 'LIVE-PARALLAX',
    'hud.engine': 'UI-Engine',
    'hud.optics': 'Optik',
    'hud.optics.v': 'Mark 8.5 Tunnel · Fresnel · 45°-Combiner',
    'hud.parallax': 'Parallax',
    'hud.povCta': 'Helm-Sicht starten ↗',
    'pov.title': 'HELM-INNENANSICHT · HUD',
    'pov.hint': 'Maus bewegen für Kopf-Parallax',
    'arch.tag': '06 / SYSTEM',
    'arch.sub': 'ZWEI CONTROLLER',
    'arch.h2a': 'Zwei Controller.',
    'arch.h2b': 'Ein Helm.',
    'arch.mask.badge': 'FACEPLATE',
    'arch.mask.title': 'Mask Controller',
    'arch.mask.l1': 'ESP32-S3 · Mark-46 HUD · MPU-92.65',
    'arch.mask.l2': 'RGBW-Augen · OTA-AP · Nasensteg-Fach',
    'arch.link': 'UART · 3,3 V',
    'arch.main.badge': 'HELMSCHALE',
    'arch.main.title': 'Main Controller',
    'arch.main.l1': 'Servos · Endschalter',
    'arch.main.l2': 'ToF · Akku · Zustand',
    'arch.cta': '360° frei inspizieren',
    'arch.top': '↑ Nach oben',
    'orbit.title': '360° INSPEKTION',
    'orbit.hint': 'Ziehen · Scrollrad · Rechtsklick',
    'orbit.eyes': 'Augen',
    'orbit.mask': 'Maske',
    'orbit.hud': 'HUD',
    'orbit.exit': 'Zurück ✕',
  },
};

let lang = 'en';

function t(key, vars) {
  const dict = I18N[lang] || I18N.en;
  let text = dict[key] ?? I18N.en[key] ?? key;
  if (vars) {
    for (const [name, value] of Object.entries(vars)) {
      text = text.split(`{${name}}`).join(String(value));
    }
  }
  return text;
}

const smoothstep = (e0, e1, x) => {
  const t = Math.max(0, Math.min(1, (x - e0) / (e1 - e0)));
  return t * t * (3 - 2 * t);
};

function evalStartupFlicker(elapsedMs) {
  if (elapsedMs <= 0) return 0;
  if (elapsedMs >= 780) return 1;
  for (let i = 1; i < STARTUP_FRAMES.length; i++) {
    const [t1, v1] = STARTUP_FRAMES[i];
    if (elapsedMs <= t1) {
      const [t0, v0] = STARTUP_FRAMES[i - 1];
      const u = (elapsedMs - t0) / Math.max(1, t1 - t0);
      return v0 + (v1 - v0) * u;
    }
  }
  return 1;
}

// =========================================================================
// DOM Elements
// =========================================================================
const canvas = document.getElementById('helmet-canvas');
const loaderEl = document.getElementById('loader');
const loaderFill = document.getElementById('loader-fill');
const loaderDetail = document.getElementById('loader-detail');

const chapters = [...document.querySelectorAll('.chapter')];
const navButtons = [...document.querySelectorAll('.chapter-nav button')];
const scrollRailFill = document.getElementById('scroll-rail-fill');
const scrollPctEl = document.getElementById('scroll-pct');

const teleEyes = document.getElementById('tele-eyes');
const teleFace = document.getElementById('tele-face');
const teleMcu = document.getElementById('tele-mcu');
const teleHud = document.getElementById('tele-hud');

const btnXray = document.getElementById('btn-xray');
const btnPov = document.getElementById('btn-pov');
const btnOrbit = document.getElementById('btn-orbit');
const orbitBanner = document.getElementById('orbit-banner');
const orbitEyesBtn = document.getElementById('orbit-eyes-btn');
const orbitFaceBtn = document.getElementById('orbit-face-btn');
const orbitHudBtn = document.getElementById('orbit-hud-btn');
const orbitExitBtn = document.getElementById('orbit-exit-btn');
const povBanner = document.getElementById('pov-banner');
const povFaceBtn = document.getElementById('pov-face-btn');
const povExitBtn = document.getElementById('pov-exit-btn');
const btnEnterPov = document.getElementById('btn-enter-pov');

const eyesBrightnessSlider = document.getElementById('eyes-brightness');
const eyesBrightnessOut = document.getElementById('eyes-brightness-out');
const btnFlickerTest = document.getElementById('btn-flicker-test');
const swatchBtns = [...document.querySelectorAll('.swatch-btn')];

const faceManualSlider = document.getElementById('face-manual-slider');
const faceManualOut = document.getElementById('face-manual-out');
const faceAngleReadout = document.getElementById('face-angle-readout');
const btnFaceOpen = document.getElementById('btn-face-open');
const btnFaceClose = document.getElementById('btn-face-close');

const pinBtns = [...document.querySelectorAll('.pin-btn')];
const pinDetailBox = document.getElementById('pin-detail-box');

const hudMirrorCanvas = document.getElementById('hud-mirror');
const hudDistChip = document.getElementById('hud-dist-chip');
const hudGyroChip = document.getElementById('hud-gyro-chip');

// =========================================================================
// Language switch (EN default, DE translation, remembered per browser)
// =========================================================================
const langButtons = [...document.querySelectorAll('.lang-btn')];

function applyLanguage(next) {
  lang = next === 'de' ? 'de' : 'en';
  try {
    localStorage.setItem('showcase-lang', lang);
  } catch { /* private mode */ }

  document.documentElement.lang = lang;
  document.title = t('meta.title');

  document.querySelectorAll('[data-i18n]').forEach((el) => {
    el.textContent = t(el.dataset.i18n);
  });
  document.querySelectorAll('[data-i18n-html]').forEach((el) => {
    el.innerHTML = t(el.dataset.i18nHtml);
  });
  document.querySelectorAll('[data-i18n-title]').forEach((el) => {
    el.title = t(el.dataset.i18nTitle);
  });
  langButtons.forEach((btn) => {
    btn.setAttribute('aria-pressed', String(btn.dataset.lang === lang));
  });

  const activePin = document.querySelector('.pin-btn.active');
  if (pinDetailBox && activePin) {
    pinDetailBox.innerHTML = t(`pin.${activePin.dataset.pingroup}`);
  }
  if (eyesBrightnessSlider && eyesBrightnessOut) {
    eyesBrightnessOut.textContent = `${Math.round((Number(eyesBrightnessSlider.value) / 255) * 100)}%`;
  }
}

langButtons.forEach((btn) => {
  btn.addEventListener('click', () => applyLanguage(btn.dataset.lang));
});

let savedLang = 'en';
try {
  savedLang = localStorage.getItem('showcase-lang') || 'en';
} catch { /* private mode */ }
applyLanguage(savedLang);

// =========================================================================
// Live Mark-46 HUD Canvas (2D Mirror + 3D Texture)
// =========================================================================
const hudMirror = new Mark46HudRenderer(hudMirrorCanvas, false);

const hud3dCanvas = document.createElement('canvas');
hud3dCanvas.width = 480;
hud3dCanvas.height = 270;
const hud3dRenderer = new Mark46HudRenderer(hud3dCanvas, true);
const hudTexture = new THREE.CanvasTexture(hud3dCanvas);
hudTexture.colorSpace = THREE.SRGBColorSpace;
hudTexture.anisotropy = 4;

// =========================================================================
// Three.js Scene, Studio Lighting & Post-Processing
// =========================================================================
const renderer = new THREE.WebGLRenderer({
  canvas,
  antialias: true,
  powerPreference: 'high-performance',
});
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 0.96;
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;

const scene = new THREE.Scene();
scene.fog = new THREE.FogExp2('#04070c', 0.2);

const camera = new THREE.PerspectiveCamera(35, window.innerWidth / window.innerHeight, 0.01, 12);
camera.position.set(0.24, 0.06, 0.56);

// Softbox studio: a soft vertical gradient dome plus two very soft strips.
// A brighter room map gave the metal hard white rectangles instead of the
// elongated satin highlights painted champagne gold should have.
// Product studio: a bright room plus two softboxes. Metal reads through the
// shape of its reflections, so the environment needs contrast — a flat grey
// dome made the armour look like matte paint.
function buildStudioEnvironment() {
  const env = new THREE.Scene();

  const canvas = document.createElement('canvas');
  canvas.width = 512;
  canvas.height = 256;
  const ctx = canvas.getContext('2d');
  const gradient = ctx.createLinearGradient(0, 0, 0, 256);
  gradient.addColorStop(0.0, '#dfe6f0');
  gradient.addColorStop(0.45, '#8e99a8');
  gradient.addColorStop(0.68, '#39414d');
  gradient.addColorStop(1.0, '#080a0e');
  ctx.fillStyle = gradient;
  ctx.fillRect(0, 0, 512, 256);
  const texture = new THREE.CanvasTexture(canvas);
  texture.colorSpace = THREE.SRGBColorSpace;
  env.add(new THREE.Mesh(
    new THREE.SphereGeometry(8, 32, 16),
    new THREE.MeshBasicMaterial({ map: texture, side: THREE.BackSide })
  ));

  // A ring of panels, like a real car studio: broad key, cool fill, two strips.
  const panel = new THREE.PlaneGeometry(1, 1);
  const add = (hex, power, position, rotation, scale) => {
    const mesh = new THREE.Mesh(
      panel,
      new THREE.MeshBasicMaterial({
        color: new THREE.Color(hex).multiplyScalar(power),
        side: THREE.DoubleSide,
      })
    );
    mesh.position.set(...position);
    mesh.rotation.set(...rotation);
    mesh.scale.set(...scale);
    env.add(mesh);
  };
  add('#fff1dd', 6.0, [-1.55, 1.25, 1.35], [0, 0.72, 0], [1.7, 1.9, 1]);   // warm key
  add('#eaf2ff', 3.2, [1.75, 0.55, 0.75], [0, -0.95, 0], [0.55, 2.2, 1]);  // cool fill
  add('#dce8f7', 4.5, [0.15, 2.1, -0.35], [1.15, 0, 0], [2.4, 0.9, 1]);     // top strip
  add('#9fc4ea', 2.4, [-0.6, 0.4, -1.9], [0, 0.35, 0], [1.1, 1.0, 1]);     // rim
  return env;
}

const pmrem = new THREE.PMREMGenerator(renderer);
scene.environment = pmrem.fromScene(buildStudioEnvironment(), 0.02).texture;
scene.environmentIntensity = 1.15;

// Studio 4-Point Lighting (soft-key, low-contrast fill, gentle rim, low top kicker)
const keyLight = new THREE.DirectionalLight('#ffeed8', 0.9);
keyLight.position.set(-0.45, 0.55, 0.55);
keyLight.castShadow = true;
keyLight.shadow.mapSize.set(1024, 1024);
keyLight.shadow.bias = -0.0006;
keyLight.shadow.normalBias = 0.004;
scene.add(keyLight);

const fillLight = new THREE.DirectionalLight('#7ec2ff', 0.5);
fillLight.position.set(0.55, 0.18, 0.35);
scene.add(fillLight);

const rimLight = new THREE.DirectionalLight('#bce6ff', 0.55);
rimLight.position.set(0.25, 0.45, -0.55);
scene.add(rimLight);

const topLight = new THREE.SpotLight('#ffffff', 0.3, 2.0, Math.PI / 3, 0.9);
topLight.position.set(-0.08, 0.62, 0.12);
scene.add(topLight);


// The eyes are emissive surfaces only. A point light inside the mask lit the
// inner shell and bled through the brow, so no physical eye light is added.

// Post-processing with selective HDR UnrealBloom
const composer = new EffectComposer(renderer);
const renderPass = new RenderPass(scene, camera);
composer.addPass(renderPass);

const bloomPass = new UnrealBloomPass(
  new THREE.Vector2(window.innerWidth, window.innerHeight),
  0.1,   // strength -> subtle glow only
  0.26,  // radius -> stays inside the lens, no halo on the brow
  1.7    // threshold -> strictly HDR emissive eyes / traces / HUD
);
composer.addPass(bloomPass);
composer.addPass(new OutputPass());

// OrbitControls (enabled in Free Explore Mode)
const controls = new OrbitControls(camera, canvas);
controls.enableDamping = true;
controls.dampingFactor = 0.065;
controls.minDistance = 0.16;
controls.maxDistance = 0.95;
controls.enabled = false;
controls.target.set(0, 0.02, 0);

// =========================================================================
// Studio Pedestal
// =========================================================================
const pedestalGroup = new THREE.Group();
pedestalGroup.position.y = -0.145;
scene.add(pedestalGroup);

const ringMat1 = new THREE.MeshBasicMaterial({
  color: '#00e5ff',
  transparent: true,
  opacity: 0.2,
  side: THREE.DoubleSide,
});
const ring1 = new THREE.Mesh(new THREE.RingGeometry(0.148, 0.151, 96), ringMat1);
ring1.rotation.x = -Math.PI / 2;
pedestalGroup.add(ring1);

const ringMat2 = new THREE.MeshBasicMaterial({
  color: '#ff2a3c',
  transparent: true,
  opacity: 0.18,
  side: THREE.DoubleSide,
});
const ring2 = new THREE.Mesh(new THREE.RingGeometry(0.182, 0.184, 6), ringMat2);
ring2.rotation.x = -Math.PI / 2;
pedestalGroup.add(ring2);

// =========================================================================
// Helmet Root & FacePlate Compound Pivot Hierarchy
// =========================================================================
const helmetRoot = new THREE.Group();
scene.add(helmetRoot);

// Compound pivot matching scripts/render_mobile_helmet.py converted to Three.js Y-up
const PIVOT = new THREE.Vector3(0, 0.025, 0.09);
const faceplatePivot = new THREE.Group();
faceplatePivot.position.copy(PIVOT);
helmetRoot.add(faceplatePivot);

const faceplateAnchor = new THREE.Group();
faceplateAnchor.position.copy(PIVOT).negate();
faceplatePivot.add(faceplateAnchor);

// Build 3D internal ESP32-S3 + ST7789 Beam-Splitter HUD inside the moving FacePlate!
const maskInternals = buildMaskInternals(hudTexture);
faceplateAnchor.add(maskInternals.root);

const shellMaterials = [];
const eyeGlowMaterials = [];

// =========================================================================
// Load Blender Draco GLB
// =========================================================================
const dracoLoader = new DRACOLoader();
dracoLoader.setDecoderPath('/node_modules/three/examples/jsm/libs/draco/gltf/');
const gltfLoader = new GLTFLoader();
gltfLoader.setDRACOLoader(dracoLoader);

gltfLoader.load(
  './assets/helmet.glb',
  (gltf) => {
    const model = gltf.scene;
    const toMoveToFaceplate = [];

    model.traverse((obj) => {
      if (!obj.isMesh) return;
      obj.castShadow = true;
      obj.receiveShadow = true;

      const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
      const upgraded = mats.map((m) => {
        if (!m) return m;
        if (m.name === 'Blue Glow') {
          const em = new THREE.MeshStandardMaterial({
            name: m.name,
            color: new THREE.Color('#071420'),
            roughness: 0.14,
            metalness: 0.2,
            emissive: new THREE.Color('#57d4ff'),
            emissiveIntensity: 0.0,
          });
          eyeGlowMaterials.push(em);
          return em;
        }
        if (m.name === 'Black Absorber') {
          return new THREE.MeshStandardMaterial({
            name: m.name,
            color: new THREE.Color('#06080d'),
            roughness: 0.45,
            metalness: 0.15,
          });
        }
        // Mark 42 finish. The packed albedo is a warm yellow metal, so the
        // tints are slightly cool to land on pale titanium-champagne instead
        // of a saturated yellow. Values are linear working-space factors.
        const isRed = m.name === 'Metallic Red';
        const isGold = m.name === 'Gold';
        const tint = isRed
          ? new THREE.Color(0.43, 0.012, 0.04)   // deep metallic crimson
          : isGold
            ? new THREE.Color(0.98, 0.94, 0.88)  // warm champagne gold
            : new THREE.Color(0.85, 0.86, 0.88); // brushed steel trim
        const phys = new THREE.MeshPhysicalMaterial({
          name: m.name,
          map: m.map,
          // The packed metallic-roughness map carries the real brushed/clear
          // coat variation; without it every panel shades as one flat gloss.
          roughnessMap: m.roughnessMap,
          metalnessMap: m.metalnessMap,
          normalMap: m.normalMap,
          normalScale: new THREE.Vector2(0.55, 0.55),
          color: tint,
          // Real painted metal: a fully metallic base and a tight clear coat,
          // so the highlights come from the environment instead of the lights.
          // 1.0 lets the authored metallic-roughness map drive the surface:
          // the packed maps were exported with factor 1, so dampening them
          // here is what made the armour look like painted plastic.
          metalness: 1.0,
          roughness: 0.55,
          clearcoat: isRed ? 0.22 : isGold ? 0.1 : 0.04,
          clearcoatRoughness: 0.3,
          envMapIntensity: isRed ? 1.0 : isGold ? 1.05 : 0.9,
          specularIntensity: 1.0,
          transparent: false,
          opacity: 1.0,
        });
        phys.userData.baseEnv = phys.envMapIntensity;
        phys.userData.baseRoughness = phys.roughness;
        phys.userData.baseClearcoat = phys.clearcoat;
        shellMaterials.push(phys);
        return phys;
      });

      obj.material = Array.isArray(obj.material) ? upgraded : upgraded[0];

      // Check ancestor/node name for FacePlate or Eyes
      let cur = obj;
      let isFacePart = false;
      while (cur) {
        if (cur.name === 'FacePlate' || cur.name === 'Eyes') {
          isFacePart = true;
          break;
        }
        cur = cur.parent;
      }
      if (isFacePart) toMoveToFaceplate.push(obj);
    });

    helmetRoot.add(model);
    for (const part of toMoveToFaceplate) {
      faceplateAnchor.attach(part);
    }

    loaderFill.style.width = '100%';
    loaderDetail.textContent = t('loader.ready');
    setTimeout(() => loaderEl.classList.add('done'), 260);
  },
  (xhr) => {
    if (xhr.total > 0) {
      const pct = Math.min(96, Math.round((xhr.loaded / xhr.total) * 100));
      loaderFill.style.width = `${pct}%`;
      loaderDetail.textContent = t('loader.progress', { mb: (xhr.loaded / 1048576).toFixed(1), pct });
    }
  },
  (err) => {
    console.error('GLB load failed:', err);
    loaderDetail.textContent = t('loader.error');
  }
);

// Load real Fusion 360 Mark 8.5 HUD Tunnel assembly inside the FacePlate
gltfLoader.load(
  './assets/hud_tunnel.glb',
  (gltf) => {
    maskInternals.attachHudTunnel(gltf.scene);
  },
  undefined,
  (err) => {
    console.error('HUD tunnel GLB load failed:', err);
  }
);

// =========================================================================
// Interactive State & Controls
// =========================================================================
const state = {
  activeChapter: 0,
  storyPos: 0,
  orbitMode: false,
  povMode: false,
  xrayMode: false,
  eyePreset: 'ice',
  eyeBrightness: 220 / 255,
  flickerStartMs: -9999,
  manualFaceplate: null, // null = driven by scroll; 0..1 = manual override in Chapter 2 / Orbit / POV
  manualEyes: null,
  manualHud: null,
  wasFaceOpen: false,
  activePinGroup: 'all',
  pointerX: 0,
  pointerY: 0,
  smoothCamPos: new THREE.Vector3(0.24, 0.06, 0.56),
  smoothCamTarget: new THREE.Vector3(-0.115, 0.012, 0.0),
  smoothFaceT: 0,
  smoothEyePower: 0,
  smoothMcu: 0,
  smoothHud: 0,
  smoothXray: 0,
  smoothPov: 0,
};

function triggerEyeFlicker() {
  state.flickerStartMs = performance.now();
}

// Nav buttons
navButtons.forEach((btn) => {
  btn.addEventListener('click', () => {
    if (state.orbitMode) setOrbitMode(false);
    if (state.povMode) setPovMode(false);
    const el = document.getElementById(btn.dataset.target);
    if (el) el.scrollIntoView({ behavior: 'smooth', block: 'center' });
  });
});

document.getElementById('btn-back-top')?.addEventListener('click', () => {
  window.scrollTo({ top: 0, behavior: 'smooth' });
});

// X-Ray button
btnXray.addEventListener('click', () => {
  state.xrayMode = !state.xrayMode;
  btnXray.setAttribute('aria-pressed', String(state.xrayMode));
});

// In-Helmet HUD POV mode
function setPovMode(on) {
  if (on && state.orbitMode) setOrbitMode(false);
  state.povMode = on;
  document.body.classList.toggle('pov-active', on);
  btnPov.setAttribute('aria-pressed', String(on));
  povBanner.hidden = !on;
  if (on) {
    state.manualFaceplate = 0;
    state.manualHud = 1;
    state.manualEyes = null;
  } else {
    state.manualFaceplate = null;
    state.manualHud = null;
  }
}

btnPov.addEventListener('click', () => setPovMode(!state.povMode));
btnEnterPov?.addEventListener('click', () => setPovMode(true));
povExitBtn?.addEventListener('click', () => setPovMode(false));
povFaceBtn?.addEventListener('click', () => {
  state.manualFaceplate = state.smoothFaceT > 0.5 ? 0 : 1;
});

// Orbit mode
function setOrbitMode(on) {
  if (on && state.povMode) setPovMode(false);
  state.orbitMode = on;
  document.body.classList.toggle('orbit-active', on);
  btnOrbit.setAttribute('aria-pressed', String(on));
  orbitBanner.hidden = !on;
  controls.enabled = on;
  if (on) {
    controls.target.copy(state.smoothCamTarget);
    controls.update();
  } else {
    state.manualEyes = null;
    state.manualFaceplate = null;
    state.manualHud = null;
  }
}

btnOrbit.addEventListener('click', () => setOrbitMode(!state.orbitMode));
document.getElementById('btn-start-orbit-end')?.addEventListener('click', () => setOrbitMode(true));
orbitExitBtn.addEventListener('click', () => setOrbitMode(false));

orbitEyesBtn.addEventListener('click', () => {
  const next = state.smoothEyePower < 0.5;
  state.manualEyes = next ? 1 : 0;
  if (next) triggerEyeFlicker();
});

orbitFaceBtn.addEventListener('click', () => {
  state.manualFaceplate = state.smoothFaceT > 0.5 ? 0 : 1;
});

orbitHudBtn.addEventListener('click', () => {
  state.manualHud = state.smoothHud > 0.5 ? 0 : 1;
});

// Eye color presets & flicker test
swatchBtns.forEach((btn) => {
  btn.addEventListener('click', () => {
    swatchBtns.forEach((b) => b.classList.remove('active'));
    btn.classList.add('active');
    state.eyePreset = btn.dataset.color;
  });
});

eyesBrightnessSlider.addEventListener('input', (e) => {
  const v = Number(e.target.value);
  state.eyeBrightness = v / 255;
  eyesBrightnessOut.textContent = `${Math.round((v / 255) * 100)}%`;
});

btnFlickerTest.addEventListener('click', () => {
  triggerEyeFlicker();
});

// Faceplate manual controls (Chapter 2)
faceManualSlider.addEventListener('input', (e) => {
  const v = Number(e.target.value) / 100;
  state.manualFaceplate = v;
  faceManualOut.textContent = `${Math.round(v * 100)}%`;
});

btnFaceOpen.addEventListener('click', () => {
  state.manualFaceplate = 1;
  faceManualSlider.value = 100;
  faceManualOut.textContent = '100%';
  btnFaceOpen.classList.add('active');
  btnFaceClose.classList.remove('active');
});

btnFaceClose.addEventListener('click', () => {
  state.manualFaceplate = 0;
  faceManualSlider.value = 0;
  faceManualOut.textContent = '0%';
  btnFaceClose.classList.add('active');
  btnFaceOpen.classList.remove('active');
});

// Pin group filter (Chapter 3)
pinBtns.forEach((btn) => {
  btn.addEventListener('click', () => {
    pinBtns.forEach((b) => b.classList.remove('active'));
    btn.classList.add('active');
    state.activePinGroup = btn.dataset.pingroup;
    pinDetailBox.innerHTML = t(`pin.${state.activePinGroup}`);
  });
});

// Pointer parallax
window.addEventListener('pointermove', (e) => {
  state.pointerX = (e.clientX / window.innerWidth) * 2 - 1;
  state.pointerY = (e.clientY / window.innerHeight) * 2 - 1;
});

// =========================================================================
// Scroll Choreography Calculation
// =========================================================================
function updateScrollStory() {
  const viewCenter = window.scrollY + window.innerHeight * 0.5;
  const centers = chapters.map((sec) => sec.offsetTop + sec.offsetHeight * 0.5);

  let pos = 0;
  if (viewCenter <= centers[0]) {
    pos = 0;
  } else if (viewCenter >= centers[centers.length - 1]) {
    pos = centers.length - 1;
  } else {
    for (let i = 0; i < centers.length - 1; i++) {
      if (viewCenter >= centers[i] && viewCenter <= centers[i + 1]) {
        const span = Math.max(1, centers[i + 1] - centers[i]);
        pos = i + (viewCenter - centers[i]) / span;
        break;
      }
    }
  }
  state.storyPos = pos;

  const nearest = Math.round(pos);
  if (nearest !== state.activeChapter) {
    const prev = state.activeChapter;
    state.activeChapter = nearest;
    // Trigger authentic startup flicker on entering Eyes chapter!
    if (nearest === 1 && prev === 0) {
      triggerEyeFlicker();
    }
    // Clear Chapter-2 manual faceplate override when leaving Chapter 2
    if (prev === 2 && !state.orbitMode) {
      state.manualFaceplate = null;
    }
  }

  chapters.forEach((ch, idx) => ch.classList.toggle('is-active', idx === nearest));
  navButtons.forEach((b, idx) => b.classList.toggle('active', idx === nearest));

  const maxScroll = Math.max(1, document.documentElement.scrollHeight - window.innerHeight);
  const pct = Math.max(0, Math.min(100, Math.round((window.scrollY / maxScroll) * 100)));
  scrollRailFill.style.height = `${pct}%`;
  scrollPctEl.textContent = `${String(pct).padStart(2, '0')}%`;
}

window.addEventListener('scroll', updateScrollStory, { passive: true });
window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
  composer.setSize(window.innerWidth, window.innerHeight);
  bloomPass.setSize(window.innerWidth, window.innerHeight);
  updateScrollStory();
});

updateScrollStory();

// =========================================================================
// Camera Keyframes per Chapter (0..5)
// =========================================================================
const KEYFRAMES = [
  // 0: Hero (Card left -> Full Helmet framed cleanly on the right)
  { pos: new THREE.Vector3(0.24, 0.06, 0.56), target: new THREE.Vector3(-0.115, 0.012, 0.0) },
  // 1: Eyes On (Card right -> Crisp 3/4 eye close-up on the left)
  { pos: new THREE.Vector3(-0.20, 0.042, 0.45), target: new THREE.Vector3(0.095, 0.018, 0.03) },
  // 2: Faceplate Lifted (Card left -> Full 3/4 showing raised faceplate & opened jaw on right)
  { pos: new THREE.Vector3(0.28, 0.095, 0.62), target: new THREE.Vector3(-0.125, 0.055, 0.0) },
  // 3: MCU & IMU Highlight (Card right -> Framing Nose-Bridge S3 + MPU-92.65 bay cleanly on the left)
  { pos: new THREE.Vector3(-0.14, 0.095, 0.36), target: new THREE.Vector3(0.055, 0.142, 0.075) },
  // 4: HUD Module Visible (Card left -> Framing real Mark 8.5 HUD Tunnel + Fresnel + Combiner on right)
  { pos: new THREE.Vector3(0.165, 0.118, 0.37), target: new THREE.Vector3(-0.035, 0.155, 0.048) },
  // 5: Architecture & Overview (Card left -> Full hero helmet framed cleanly on right)
  { pos: new THREE.Vector3(0.25, 0.06, 0.60), target: new THREE.Vector3(-0.14, 0.015, 0.0) },
];

function sampleCamera(storyPos) {
  const i = Math.min(KEYFRAMES.length - 2, Math.max(0, Math.floor(storyPos)));
  const u = smoothstep(0, 1, storyPos - i);
  const pos = KEYFRAMES[i].pos.clone().lerp(KEYFRAMES[i + 1].pos, u);
  const target = KEYFRAMES[i].target.clone().lerp(KEYFRAMES[i + 1].target, u);
  return { pos, target };
}

// =========================================================================
// Main Render Loop
// =========================================================================
let lastTime = performance.now();
let lastScrollY = -1;

function animate(nowMs) {
  requestAnimationFrame(animate);
  if (window.scrollY !== lastScrollY) {
    lastScrollY = window.scrollY;
    updateScrollStory();
  }
  const dt = Math.min(0.05, (nowMs - lastTime) / 1000);
  lastTime = nowMs;
  const timeSec = nowMs / 1000;
  const sp = state.storyPos;

  // --- Target Subsystem States from Scroll Position ---
  // Faceplate Open: 0 -> 1 in Chapter 2 (1.35..1.95), stays open through Chapter 3 & 4 (MCU + HUD), closes for Finale (4.35..4.85)
  let targetFace = smoothstep(1.38, 1.95, sp) * (1 - smoothstep(4.32, 4.85, sp));
  if (state.manualFaceplate !== null) targetFace = state.manualFaceplate;

  // Eyes ALWAYS turn ON when the mask closes and ALWAYS turn OFF when it opens.
  const isFaceOpen = targetFace > 0.15;
  if (state.wasFaceOpen && !isFaceOpen) {
    state.manualEyes = null;
    triggerEyeFlicker();
  } else if (isFaceOpen) {
    state.manualEyes = null;
  }
  state.wasFaceOpen = isFaceOpen;

  let targetEyes = 1 - smoothstep(0.05, 0.28, state.smoothFaceT);
  if (state.manualEyes !== null && !isFaceOpen) targetEyes = state.manualEyes;

  // Apply authentic 780ms startup flicker envelope when active
  const flickerElapsed = nowMs - state.flickerStartMs;
  const flickerEnv = flickerElapsed >= 0 && flickerElapsed < 850 ? evalStartupFlicker(flickerElapsed) : 1.0;
  const desiredEyeOut = targetEyes * flickerEnv * state.eyeBrightness;

  // Microcontroller highlight: peaks in Chapter 3 (2.55..3.55)
  let targetMcu = smoothstep(2.45, 2.9, sp) * (1 - smoothstep(3.55, 4.05, sp));
  if (state.orbitMode) targetMcu = 0.7;

  // HUD Optical Module: peaks in Chapter 4 (3.45..4.45), active in Helmet POV
  let targetHud = smoothstep(3.4, 3.85, sp) * (1 - smoothstep(4.45, 4.9, sp));
  if (state.manualHud !== null) targetHud = state.manualHud;

  // Smooth damping
  const damp = 1 - Math.exp(-7.5 * dt);
  state.smoothEyePower += (desiredEyeOut - state.smoothEyePower) * (flickerElapsed < 800 ? 0.55 : damp);
  state.smoothFaceT += (targetFace - state.smoothFaceT) * damp;
  state.smoothMcu += (targetMcu - state.smoothMcu) * damp;
  state.smoothHud += (targetHud - state.smoothHud) * damp;
  state.smoothPov += ((state.povMode ? 1 : 0) - state.smoothPov) * damp;

  const targetXray = state.xrayMode ? 1.0 : 0.0;
  state.smoothXray += (targetXray - state.smoothXray) * damp;

  // Adjust FOV smoothly for wide-angle in-helmet POV
  const desiredFov = 35 + state.smoothPov * 23;
  if (Math.abs(camera.fov - desiredFov) > 0.05) {
    camera.fov = desiredFov;
    camera.updateProjectionMatrix();
  }

  // --- Apply Compound FacePlate Kinematics (matching scripts/render_mobile_helmet.py) ---
  const tFace = state.smoothFaceT;
  const release = smoothstep(0, 0.2, tFace);
  const lift = smoothstep(0.12, 1.0, tFace);
  // In Three.js Y-up: +Y is up, -Z is back over the crown, +Z is forward release
  faceplatePivot.position.set(
    0,
    PIVOT.y + 0.14 * lift,
    PIVOT.z + 0.012 * release - 0.055 * lift
  );
  faceplatePivot.rotation.x = -THREE.MathUtils.degToRad(26) * lift;

  if (faceAngleReadout) {
    faceAngleReadout.textContent = `${(26 * lift).toFixed(1)}°`;
  }

  // --- Apply Eye Color, Emissive & POV See-Through Lens Translucency ---
  const preset = EYE_PRESETS[state.eyePreset] || EYE_PRESETS.ice;
  const isEyeTransp = state.smoothPov > 0.02;
  for (const em of eyeGlowMaterials) {
    if (em.transparent !== isEyeTransp) {
      em.transparent = isEyeTransp;
      em.depthWrite = !isEyeTransp;
      em.needsUpdate = true;
    }
    em.opacity = 1.0 - state.smoothPov * 0.84;
    em.emissive.copy(preset.color);
    em.emissiveIntensity = (0.04 + state.smoothEyePower * 2.4) * (1.0 - state.smoothPov * 0.65);
  }

  // --- Apply X-Ray Shell Translucency (auto cutaway in MCU & HUD chapters, or manual X-Ray; solid in POV) ---
  const autoXray = state.povMode ? 0.0 : Math.max(state.smoothMcu * 0.80, state.smoothHud * 0.68);
  const effectiveXray = Math.max(state.smoothXray, autoXray);
  const shellOp = 1.0 - effectiveXray * 0.80;
  // Dim keyLight & environment gently during X-Ray cutaway so internal PCB & hologram read razor-sharp without glare
  keyLight.intensity = 0.9 * (1.0 - effectiveXray * 0.5);
  scene.environmentIntensity = 1.15 * (1.0 - effectiveXray * 0.45);
  for (const sm of shellMaterials) {
    const isTransp = shellOp < 0.99;
    if (sm.transparent !== isTransp) {
      sm.transparent = isTransp;
      sm.depthWrite = !isTransp;
      sm.needsUpdate = true;
    }
    sm.opacity = shellOp;
    // A translucent metal still mirrors the studio, which read as glare across
    // the brow during the cutaway; reflections fade with the shell.
    sm.envMapIntensity = sm.userData.baseEnv * (1 - effectiveXray * 0.7);
    sm.roughness = sm.userData.baseRoughness + 0.22 * effectiveXray;
    sm.clearcoat = sm.userData.baseClearcoat * (1 - 0.75 * effectiveXray);
  }

  // --- Update Live Mark-46 HUD (both 2D Mirror & 3D Texture) ---
  hudMirror.update(nowMs, state.pointerX, state.pointerY, true);
  const hudActive = state.smoothHud > 0.05;
  hud3dRenderer.update(nowMs, state.pointerX, state.pointerY, true);
  if (hudActive) hudTexture.needsUpdate = true;

  if (hudDistChip) hudDistChip.textContent = `LIDAR: ${hudMirror.distanceMm} mm`;
  if (hudGyroChip) hudGyroChip.textContent = `GYRO: ${hudMirror.yawRate.toFixed(1)}°/s`;

  // --- Update 3D Internal Electronics ---
  maskInternals.update({
    timeSec,
    mcuHighlight: state.smoothMcu,
    activePinGroup: state.activePinGroup,
    hudPower: state.smoothHud,
    povWeight: state.smoothPov,
    eyeGlowColor: preset.color,
    eyeIntensity: state.smoothEyePower,
  });

  // --- Camera Choreography vs In-Helmet POV vs Free Orbit vs Fixed Inspection Camera ---
  if (fixedCam.active) {
    camera.position.copy(fixedCam.pos);
    camera.lookAt(fixedCam.target);
    helmetRoot.position.y = 0;
    helmetRoot.rotation.set(0, 0, 0);
  } else if (state.povMode) {
    const povPos = new THREE.Vector3(0.034, 0.012, -0.042);
    const povTarget = new THREE.Vector3(
      0.025 + state.pointerX * 0.018,
      0.013 - state.pointerY * 0.014,
      0.22
    );
    state.smoothCamPos.lerp(povPos, damp);
    state.smoothCamTarget.lerp(povTarget, damp);
    camera.position.copy(state.smoothCamPos);
    camera.lookAt(state.smoothCamTarget);
    helmetRoot.position.y = 0;
    helmetRoot.rotation.x += (0 - helmetRoot.rotation.x) * 0.12;
    helmetRoot.rotation.y += (0 - helmetRoot.rotation.y) * 0.12;
  } else if (!state.orbitMode) {
    const { pos, target } = sampleCamera(sp);
    state.smoothCamPos.lerp(pos, damp);
    state.smoothCamTarget.lerp(target, damp);
    camera.position.copy(state.smoothCamPos);
    camera.lookAt(state.smoothCamTarget);

    // Subtle organic hover & pointer parallax on the helmet
    helmetRoot.position.y = Math.sin(timeSec * 1.15) * 0.0028;
    const targetRotY = state.pointerX * 0.055 + (sp > 4.6 ? Math.sin(timeSec * 0.45) * 0.28 : 0);
    const targetRotX = state.pointerY * 0.025;
    helmetRoot.rotation.y += (targetRotY - helmetRoot.rotation.y) * 0.08;
    helmetRoot.rotation.x += (targetRotX - helmetRoot.rotation.x) * 0.08;
  } else {
    helmetRoot.position.y = 0;
    helmetRoot.rotation.x += (0 - helmetRoot.rotation.x) * 0.08;
    helmetRoot.rotation.y += (0 - helmetRoot.rotation.y) * 0.08;
    controls.update();
  }

  // Pedestal rings
  ring1.rotation.z = timeSec * 0.14;
  ring2.rotation.z = -timeSec * 0.09;

  // --- Telemetry Pill Readout ---
  teleEyes.textContent =
    state.smoothEyePower > 0.12
      ? `${t(`eye.${state.eyePreset}`)} · ${Math.round(state.smoothEyePower * 100)}%`
      : t('tele.off');
  teleFace.textContent =
    tFace < 0.05 ? t('tele.closed') : tFace > 0.95 ? t('tele.open') : t('tele.moving', { pct: Math.round(tFace * 100) });
  teleMcu.textContent = state.smoothMcu > 0.4 ? t('tele.active') : 'S3-N16R8 · MPU-92.65';
  teleHud.textContent = state.smoothHud > 0.4 ? t('tele.projected') : 'ST7789 · 240×135';

  composer.render();
}

// =========================================================================
// Fixed inspection camera — lets the local QA pass aim the studio camera at a
// material border or panel seam instead of the scroll choreography.
// =========================================================================
const fixedCam = { active: false, pos: new THREE.Vector3(), target: new THREE.Vector3() };

window.__showcase = {
  THREE,
  scene,
  camera,
  renderer,
  helmetRoot,
  faceplatePivot,
  shellMaterials,
  state,
  setCamera(pos, target) {
    fixedCam.pos.fromArray(pos);
    fixedCam.target.fromArray(target);
    fixedCam.active = true;
  },
  clearCamera() {
    fixedCam.active = false;
  },
  boundingBoxes() {
    const out = {};
    helmetRoot.traverse((obj) => {
      if (!obj.isMesh) return;
      const box = new THREE.Box3().setFromObject(obj);
      const entry = out[obj.name] || (out[obj.name] = { min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity] });
      entry.min = entry.min.map((v, i) => Math.min(v, box.min.getComponent(i)));
      entry.max = entry.max.map((v, i) => Math.max(v, box.max.getComponent(i)));
    });
    return out;
  },
};

requestAnimationFrame(animate);
