import {envelope,duties,acceptSnapshot,phaseAt,eyeCommand,hudCommand,validOtaPassword,validAlertText,damageSources} from './state.js';

const $=id=>document.getElementById(id);
function syncDamageSource(style){
  const el=$('hud-damage-source');
  if(el)el.textContent=damageSources[Number(style)]||damageSources[0];
}

const EN={
  'HELM':'HELMET',
  'Verbinde …':'Connecting …',
  'Verbunden':'Connected',
  'Vorschau':'Preview',
  'Update':'Updating',
  'Offline':'Offline',
  'Augen aus':'Eyes off',
  'Augen ausgeschaltet':'Eyes off',
  'Augen einschalten':'Turn eyes on',
  'Augen ausschalten':'Turn eyes off',
  'Augen ein- oder ausschalten':'Toggle eyes on or off',
  'Lichtfarbe':'Eye light color',
  'Helligkeit':'Brightness',
  'Maske':'Faceplate',
  'Geschlossen':'Closed',
  'Geöffnet':'Open',
  'Öffnen':'Open',
  'Schließen':'Close',
  'Maske öffnen':'Open faceplate',
  'Maske schließen':'Close faceplate',
  'Maske geöffnet · Vorschau':'Faceplate open · preview',
  'Licht':'Light',
  'Farbmodus':'Color mode',
  'Farbmodus wählen':'Select color mode',
  'Feinabstimmung':'Fine tuning',
  'Gesamthelligkeit':'Master brightness',
  'Weißkanal':'White channel',
  'Verhalten':'Behavior',
  'Einschalt-Flackern':'Startup flicker',
  'Authentischer Startimpuls beim Einschalten':'Authentic ignition flicker on power-up',
  'Startflackern aktiv':'Startup flicker active',
  'Direktes Licht':'Steady light',
  'Eisblau':'Ice Blue',
  'Klassischer Mark-Look':'Classic Mark look',
  'Weiß':'White',
  'Maximale Leuchtkraft':'Maximum output',
  'Rot':'Red',
  'Intensives Rotlicht':'Intense red glow',
  'Benutzerdefiniert':'Custom',
  'Aktiv':'Active',
  'Ein':'On',
  'Aus':'Off',
  'Überträgt':'Transferring',
  'Update läuft · grün pulsierend':'Updating · pulsing green',
  'Update-Puls aktiv':'Update pulse active',
  'Grüner Status-Puls während Übertragung':'Green status pulse during transfer',
  'System':'System',
  'Direkt-WLAN · 192.168.4.1':'Direct Wi-Fi · 192.168.4.1',
  'Lokale App-Vorschau · Kein ESP':'Local app preview · No ESP',
  'Verbindung zum Helm wird gesucht …':'Searching for helmet …',
  'Lokal':'Local',
  'Live':'Live',
  'Software-Update':'Software update',
  'Kabelloses Update':'Wireless update',
  '5-Minuten-Fenster über das Helm-WLAN':'5-minute window over helmet Wi-Fi',
  'Schaltet den Empfang für eine neue Helm-Firmware frei. Während der Übertragung pulsieren die Augen grün.':'Opens the helmet for wireless firmware updates. The eyes pulse green during transfer.',
  'Firmware wird übertragen …':'Transferring firmware …',
  'Update-Modus aktivieren':'Enable update mode',
  'Update-Modus beenden':'Disable update mode',
  'Erweiterte Optionen':'Advanced options',
  'Standard-Zugang':'Default access',
  'Nutzt Standard-Schlüssel':'Uses default key',
  'Standard-Zugang verwenden':'Use default access',
  'Eigenes Sitzungspasswort':'Custom session password',
  '8–64 Zeichen, ohne Leerzeichen':'8–64 chars, no spaces',
  'Befehl kopieren':'Copy command',
  'Kopieren':'Copy',
  'Kopiert ✓':'Copied ✓',
  'Gerätedaten':'Device info',
  'WLAN-Netzwerk':'Wi-Fi network',
  'Adresse':'Address',
  'Maskenantrieb':'Faceplate drive',
  'Betrieb':'Mode',
  'Lokal · Offline':'Local · Offline',
  'Simulation':'Simulation',
  'Direkt vom Helm':'Direct from helmet',
  'Hauptnavigation':'Main navigation',
  'Helm':'Helmet',
  'Zustand geändert. Bitte erneut bedienen.':'State changed. Please try again.',
  'OTA-Passwort: 8–64 sichtbare ASCII-Zeichen ohne Leerzeichen.':'OTA password: 8–64 visible ASCII chars, no spaces.',
  'Befehl konnte nicht kopiert werden.':'Could not copy command.',
  'Helmbilder konnten nicht geladen werden.':'Could not load helmet images.',
  'HUD-Interface':'HUD Interface',
  'HUD-Interface wählen':'Select HUD interface',
  'Display-Helligkeit':'Display brightness',
  'Aktionen':'Actions',
  'Boot-Sequenz':'Boot sequence',
  'Öffnen-FX':'Open FX',
  'Helm öffnen':'Open helmet',
  'Helm schließen':'Close helmet',
  'Glitch':'Glitch',
  'Distanz-Lock':'Range lock',
  'J.A.R.V.I.S. Nachricht':'J.A.R.V.I.S. message',
  'ASCII-Text (max. 28 Zeichen)':'ASCII text (max 28 chars)',
  'Senden':'Send',
  'Quittieren':'Acknowledge',
  'Alarme quittiert':'Alerts acknowledged',
  'Optik & Sensorik':'Optics & sensors',
  'Boot-Animation':'Boot animation',
  'Startsequenz beim Einschalten':'Startup sequence on power-up',
  'Mark VII Montage':'Mark VII Assembly',
  'J.A.R.V.I.S. Neural Iris':'J.A.R.V.I.S. Neural Iris',
  'Arc-Reaktor Overdrive':'Arc Reactor Overdrive',
  'Nanotech-Gewebe':'Nano Weave',
  'Mark 42 Modular-Lock':'Mark 42 Modular Lock',
  '3-Stufen-Glow':'3-step glow',
  'Optischer Bloom-Halo für die Strahlteiler-Linse':'Optical bloom halo for beam-splitter lens',
  'Augen-Sync':'Eye sync',
  'Augenfarbe automatisch an HUD-Modus anpassen':'Match eye LEDs automatically to HUD mode',
  'Impact-Glitch':'Impact glitch',
  'Störungs-Effekt bei starken Stößen (IMU)':'Glitch effect on strong impacts (IMU)',
  'Auto-Standby':'Auto standby',
  'Display dimmen, wenn Maske hochgeklappt ist':'Dim display when faceplate is tilted open',
  'Live Parallax-Tuner':'Live parallax tuner',
  'Max. Auslenkung X':'Max deflection X',
  'Max. Auslenkung Y':'Max deflection Y',
  'Rückkehrzeit':'Return time',
  'Dämpfung':'Damping',
  'Optik-Versatz X':'Optical offset X',
  'Optik-Versatz Y':'Optical offset Y',
  'Kalibrierraster':'Calibration grid',
  'Kanten-Glättung':'Anti-aliasing',
  'Weiche Linien und Bögen (Anti-Aliasing)':'Soft lines and arcs (anti-aliasing)',
    'Kopf-Gesten': 'Head gestures',
  'Lesbarkeits-Profil': 'Legibility profile',
  'Tag, Nacht oder automatisch nach Uhrzeit': 'Day, night or automatic by clock',
  'Standard': 'Standard',
  'Tag': 'Day',
  'Nacht': 'Night',
  'Auto (Uhr)': 'Auto (clock)',
  'Nicken quittiert, Kopfschütteln schließt, Neigen wechselt den Modus':'Nod acknowledges, shake dismisses, tilt-hold changes mode',
  '10-px-Raster zum Ausrichten der Optik':'10 px grid to align the optics',
  'Mark 46 Pro':'Mark 46 Pro',
  'Civil War Hex-Reticle & Kompass':'Civil War hex reticle & compass',
  'Combat / Red Tactical':'Combat / Red Tactical',
  'Rotes Taktik-Reticle & G-Last':'Red tactical reticle & G-load',
  'Flight / Horizon':'Flight / Horizon',
  'Pitch-Ladder & Roll-Horizont':'Pitch ladder & roll horizon',
  'RF Signal Radar':'RF Signal Radar',
  '2,4-GHz Wi-Fi RSSI & Spektrum':'2.4 GHz Wi-Fi RSSI & spectrum',
  '3D Suit Core':'3D Suit Core',
  '3D-Wireframe, IMU-Welle & System':'3D wireframe, IMU scope & stats',
  'Stealth / Night-Ops':'Stealth / Night-Ops',
  'Gedimmtes Nacht-Bernstein, Augen aus':'Dimmed night amber, eyes off',
  'Mark II Test-Flug':'Mark II Test Flight',
  'Eisblauer Blueprint-HUD, Kalibrierringe, High-G-Warnung':'Ice-blue blueprint HUD, calibration rings, high-G caution',
  'Mark III Classic':'Mark III Classic',
  'Gold-amber Klassik-HUD, Doppelbogen & Zahnkranz-Reticle':'Gold-amber classic HUD, dual arcs & segmented reticle',
  'Mark 42 (Iron Man 3)':'Mark 42 (Iron Man 3)',
  'Gold-Cyan Hologramm-HUD, Modular-Ring & Optik-Flares':'Gold-cyan holographic HUD, modular ring & optical flares',
  'Battle-Damage':'Battle Damage',
  'Aktives HUD permanent verglitchen & verzerren':'Continuously glitch & distort active HUD',
  'Schadensart':'Damage model',
  'Optik-Ausfall, Hitze oder Signalverlust':'Optics fault, heat or signal loss',
  'Optik-Ausfall':'Optics / impact fault',
  'Thermischer Schaden':'Thermal damage',
  'Signalverlust':'Signal loss',
  'Nachricht: 1–28 sichtbare ASCII-Zeichen.':'Message: 1–28 visible ASCII chars.',
  'Horizont-Kalibrierung':'Horizon calibration',
  'Maske gerade halten und aktuelle Lage dauerhaft als 0° speichern':'Hold mask level and save current pose permanently as 0°',
  'Kalibrieren':'Calibrate',
  'Zurücksetzen':'Reset',
  'Horizont gespeichert':'Horizon calibrated & saved',
  'Kalibrierung zurückgesetzt':'Calibration reset'
};

let lang='de';
try{if(localStorage.getItem('mark42-lang')==='en')lang='en';}catch{}
function t(de){return lang==='en'?(EN[de]??de):de;}

const presets=[
  {label:'Eisblau',sub:'Klassischer Mark-Look',color:[0,120,255,160],swatch:'#69d5ff',accent:'73, 201, 255'},
  {label:'Weiß',sub:'Maximale Leuchtkraft',color:[0,0,0,255],swatch:'#effaff',accent:'220, 244, 255'},
  {label:'Rot',sub:'Intensives Rotlicht',color:[255,0,0,0],swatch:'#ff3654',accent:'255, 62, 92'}
];

const hudModes=[
  {id:0,label:'Mark 46 Pro',sub:'Civil War Hex-Reticle & Kompass',swatch:'#00e5ff'},
  {id:1,label:'Combat / Red Tactical',sub:'Rotes Taktik-Reticle & G-Last',swatch:'#ff3654'},
  {id:2,label:'Flight / Horizon',sub:'Pitch-Ladder & Roll-Horizont',swatch:'#00ffaa'},
  {id:3,label:'RF Signal Radar',sub:'2,4-GHz Wi-Fi RSSI & Spektrum',swatch:'#38e88a'},
  {id:4,label:'3D Suit Core',sub:'3D-Wireframe, IMU-Welle & System',swatch:'#effaff'},
  {id:5,label:'Stealth / Night-Ops',sub:'Gedimmtes Nacht-Bernstein, Augen aus',swatch:'#ff8c00'},
  {id:6,label:'Mark II Test-Flug',sub:'Eisblauer Blueprint-HUD, Kalibrierringe, High-G-Warnung',swatch:'#bfe9ff'},
  {id:7,label:'Mark III Classic',sub:'Gold-amber Klassik-HUD, Doppelbogen & Zahnkranz-Reticle',swatch:'#ffb000'},
  {id:8,label:'Mark 42 (Iron Man 3)',sub:'Gold-Cyan Hologramm-HUD, Modular-Ring & Optik-Flares',swatch:'#ffc44d'}
];

let config,snapshot,received=0,rtt=0,busy=false,inFlight=false,preview=0,target=0,frameCount=21,wasFaceOpen=false,previewFlickerAt=-1e9,smoothEye=0,lastDraw='',copied=false;
let pendingEyes=null,pendingHud=null,clockSyncedBoot='',draggingSlider=null,lastAccent='',lastEyesOn=null,lastOtaActive=null,lastStageKey='',lastManualOpen=null;
let lastEyeDisabled=null,lastHudDisabled=null,lastOtaEnableDis=null,lastOtaDisableDis=null,lastOtaFieldsDis=null,lastConnected=null;
const eyeControls=['power-toggle','power-switch-light','brightness','brightness-light','white','startup-flicker'].map($).filter(Boolean);
const hudControls=['hud-backlight','hud-boot-style','hud-glow','hud-eye-sync','hud-impact-glitch','hud-battle-damage','hud-damage-style','hud-auto-sleep','hud-max-x','hud-max-y','hud-return-ms','hud-damping','hud-center-x','hud-center-y','hud-calib-grid','hud-aa-lines','hud-gestures','hud-profile','hud-act-boot','hud-act-open','hud-act-glitch','hud-act-lock','hud-act-level','hud-act-level-reset','hud-act-alert','hud-act-ack'].map($).filter(Boolean);

function fresh(){return !!snapshot&&performance.now()-received<1500;}
function canControl(){return fresh()&&!snapshot.ota.busy;}
function setToast(text){const el=$('message');if(el.textContent!==(text||''))el.textContent=text||'';if(el.hidden!==!text)el.hidden=!text;}
function setText(el,text){if(el.textContent!==text)el.textContent=text;}
function setAttr(el,name,val){const s=String(val);if(el.getAttribute(name)!==s)el.setAttribute(name,s);}
function setHidden(el,hidden){if(el.hidden!==hidden)el.hidden=hidden;}

function matchingPreset(eyes){
  return presets.findIndex(p=>p.color.slice(0,3).every((v,i)=>v===eyes.color[i]));
}

function setSliderLevel(input,value){
  const lvl=`${(Number(value)/255)*100}%`;
  if(input.style.getPropertyValue('--level')!==lvl)input.style.setProperty('--level',lvl);
}

function enableControls(){
  const eyeDisabled=!canControl();
  if(eyeDisabled!==lastEyeDisabled){
    lastEyeDisabled=eyeDisabled;
    [...eyeControls,...document.querySelectorAll('.preset-pill,.preset-row[data-preset]')].forEach(c=>{c.disabled=eyeDisabled;});
  }
  const hudDisabled=!canControl()||!snapshot?.hud;
  if(hudDisabled!==lastHudDisabled){
    lastHudDisabled=hudDisabled;
    [...hudControls,...document.querySelectorAll('.hud-mode-row,.hud-chip')].forEach(c=>{c.disabled=hudDisabled;});
  }
  const otaActive=!!snapshot?.ota.active,otaBusy=!!snapshot?.ota.busy;
  const otaEnableDis=!fresh()||busy||otaActive||otaBusy;
  const otaDisableDis=!fresh()||busy||!otaActive||otaBusy;
  const otaFieldsDis=otaActive||otaBusy||busy;
  if(otaEnableDis!==lastOtaEnableDis){lastOtaEnableDis=otaEnableDis;$('ota-enable').disabled=otaEnableDis;}
  if(otaDisableDis!==lastOtaDisableDis){lastOtaDisableDis=otaDisableDis;$('ota-disable').disabled=otaDisableDis;}
  if(otaFieldsDis!==lastOtaFieldsDis){
    lastOtaFieldsDis=otaFieldsDis;
    for(const id of ['ota-standard','ota-password'])$(id).disabled=otaFieldsDis;
  }
}

function updateTheme(eyes,presetIndex){
  const ota=!!eyes?.otaIndicator;
  const on=!!eyes?.on;
  const preset=presets[presetIndex]??presets[0];
  const accent=ota?'56, 232, 138':preset.accent;
  if(accent!==lastAccent){
    lastAccent=accent;
    document.documentElement.style.setProperty('--accent-rgb',accent);
  }
  if(on!==lastEyesOn){
    lastEyesOn=on;
    document.body.classList.toggle('eyes-on',on);
  }
  if(ota!==lastOtaActive){
    lastOtaActive=ota;
    document.body.classList.toggle('ota-active',ota);
  }
}

function syncFaceplateLabels(){
  setAttr($('face-toggle'),'aria-pressed',!!target);
  setText($('face-toggle'),t(target?'Schließen':'Öffnen'));
  setText($('face-preview-state'),t(target?'Geöffnet':'Geschlossen'));
  setAttr($('helmet-tap'),'aria-pressed',!!target);
  setAttr($('helmet-tap'),'aria-label',t(target?'Maske schließen':'Maske öffnen'));
}

function syncHudOpenButton(){
  const btn=$('hud-act-open');
  if(!btn)return;
  const open=snapshot?.hud?!!snapshot.hud.manualOpen:!!target;
  setAttr(btn,'aria-pressed',open);
  setText(btn,t(open?'Helm schließen':'Helm öffnen'));
  btn.classList.toggle('selected',open);
}

function syncConnectionLabels(){
  const connected=fresh(),sim=!!snapshot?.simulation;
  if(connected!==lastConnected){
    lastConnected=connected;
    document.body.classList.toggle('connected',connected);
  }
  setText($('connection'),t(connected?(snapshot.eyes.otaIndicator?'Update':sim?'Vorschau':'Verbunden'):'Offline'));
  setText($('link-state'),t(connected?(sim?'Lokal':'Live'):'Offline'));
  setText($('system-sub'),t(connected?(sim?'Lokale App-Vorschau · Kein ESP':'Direkt-WLAN · 192.168.4.1'):'Verbindung zum Helm wird gesucht …'));
  setText($('system-mode'),t(connected?(sim?'Simulation':'Direkt vom Helm'):'Offline'));
}

function syncStageStatus(){
  if(!snapshot){setText($('stage-status'),t('Augen aus'));return;}
  const s=snapshot.eyes,preset=presets[matchingPreset(s)],pct=Math.round(s.brightness/255*100);
  const presetLabel=preset?t(preset.label):t('Benutzerdefiniert');
  const txt=s.otaIndicator?t('Update läuft · grün pulsierend'):preview>0.22?t('Maske geöffnet · Vorschau'):s.on?`${presetLabel} · ${pct} %`:t('Augen aus');
  if(txt!==lastStageKey){lastStageKey=txt;setText($('stage-status'),txt);}
}

function display(){
  if(!snapshot)return;
  const s=snapshot.eyes,presetIdx=matchingPreset(s),preset=presets[presetIdx];
  const pct=Math.round(s.brightness/255*100);
  updateTheme(s,presetIdx);

  $('power-toggle').classList.toggle('on',s.on);
  setAttr($('power-toggle'),'aria-pressed',s.on);
  setAttr($('power-toggle'),'aria-label',t(s.on?'Augen ausschalten':'Augen einschalten'));
  setText($('power-caption'),t(s.on?'Augen ausschalten':'Augen einschalten'));
  if($('power-switch-light').checked!==s.on)$('power-switch-light').checked=s.on;

  syncStageStatus();

  const active=document.activeElement;
  if(draggingSlider!==$('brightness')&&active!==$('brightness')&&Number($('brightness').value)!==s.brightness)$('brightness').value=s.brightness;
  if(draggingSlider!==$('brightness-light')&&active!==$('brightness-light')&&Number($('brightness-light').value)!==s.brightness)$('brightness-light').value=s.brightness;
  if(draggingSlider!==$('white')&&active!==$('white')&&Number($('white').value)!==s.color[3])$('white').value=s.color[3];

  const bVal=draggingSlider===$('brightness')?$('brightness').value:draggingSlider===$('brightness-light')?$('brightness-light').value:s.brightness;
  const bPct=`${Math.round(bVal/255*100)} %`;
  const wVal=draggingSlider===$('white')?$('white').value:s.color[3];
  setText($('brightness-value'),bPct);
  setText($('brightness-light-value'),bPct);
  setText($('white-value'),`${Math.round(wVal/255*100)} %`);
  setSliderLevel($('brightness'),bVal);
  setSliderLevel($('brightness-light'),bVal);
  setSliderLevel($('white'),wVal);

  if($('startup-flicker').checked!==s.startupFlicker)$('startup-flicker').checked=s.startupFlicker;

  const orb=$('light-orb'),orbColor=s.otaIndicator?'#38e88a':(preset?preset.swatch:`rgb(${s.color[0]},${s.color[1]},${s.color[2]})`);
  if(orb.style.getPropertyValue('--swatch')!==orbColor)orb.style.setProperty('--swatch',orbColor);
  const orbOp=s.on||s.otaIndicator?'1':'0.35';
  if(orb.style.opacity!==orbOp)orb.style.opacity=orbOp;

  setText($('light-summary-title'),s.otaIndicator?t('Update-Puls aktiv'):s.on?`${preset?t(preset.label):t('Aktiv')} · ${t('Ein')}`:t('Augen ausgeschaltet'));
  const flickerSub=t(s.startupFlicker?'Startflackern aktiv':'Direktes Licht');
  setText($('light-summary-sub'),s.otaIndicator?t('Grüner Status-Puls während Übertragung'):lang==='en'?`${pct} % brightness · ${flickerSub}`:`${pct} % Helligkeit · ${flickerSub}`);

  document.querySelectorAll('.preset-pill,.preset-row[data-preset]').forEach(btn=>{
    const selected=Number(btn.dataset.preset)===presetIdx;
    btn.classList.toggle('selected',selected);
    setAttr(btn,'aria-pressed',selected);
  });

  const ota=snapshot.ota;
  setText($('ota-badge'),t(ota.busy?'Überträgt':ota.active?'Aktiv':'Aus'));
  const badgeCls=`status-tag${ota.busy?' busy':ota.active?' active':''}`;
  if($('ota-badge').className!==badgeCls)$('ota-badge').className=badgeCls;
  setHidden($('ota-enable'),ota.active||ota.busy);
  setHidden($('ota-disable'),!ota.active||ota.busy);

  const countdown=`${Math.floor(ota.seconds/60)}:${String(ota.seconds%60).padStart(2,'0')}`;
  setHidden($('ota-status-row'),!ota.active||ota.busy);
  if(ota.active&&!ota.busy){
    setText($('ota-status-text'),lang==='en'?`Update mode active · ${countdown} remaining`:`Update-Modus aktiv · ${countdown} verbleibend`);
  }

  setHidden($('ota-error'),!ota.error);
  setText($('ota-error'),ota.error||'');

  setHidden($('ota-progress-wrap'),!ota.busy);
  setText($('ota-progress-pct'),`${ota.progress} %`);
  const fillW=`${ota.progress}%`;
  if($('ota-progress-fill').style.width!==fillW)$('ota-progress-fill').style.width=fillW;
  const bar=$('ota-progress-wrap').querySelector('.progress-track');
  if(bar)setAttr(bar,'aria-valuenow',ota.progress);

  const hud=snapshot.hud;
  if(hud){
    const hm=hudModes[hud.mode]??hudModes[0];
    setText($('hud-summary-title'),t(hm.label));
    const blPct=Math.round(hud.backlight/255*100);
    const imuTxt=hud.imuOk?`IMU ${Number(hud.tempC).toFixed(1)} °C`:(lang==='en'?'IMU Sim':'IMU Sim');
    setText($('hud-summary-sub'),`${blPct} % · ${imuTxt}`);
    setText($('hud-fps-badge'),`${hud.fps} FPS`);

    document.querySelectorAll('.hud-mode-row').forEach(btn=>{
      const selected=Number(btn.dataset.mode)===hud.mode;
      btn.classList.toggle('selected',selected);
      setAttr(btn,'aria-pressed',selected);
    });

    const syncSlider=(el,outEl,val,fmt)=>{
      if(draggingSlider!==el&&active!==el&&Number(el.value)!==val)el.value=val;
      const shown=draggingSlider===el?Number(el.value):val;
      setText(outEl,fmt(shown));
      const min=Number(el.min)||0,max=Number(el.max)||255;
      const lvl=`${((shown-min)/Math.max(1,max-min))*100}%`;
      if(el.style.getPropertyValue('--level')!==lvl)el.style.setProperty('--level',lvl);
    };
    syncSlider($('hud-backlight'),$('hud-backlight-value'),hud.backlight,v=>`${Math.round(v/255*100)} %`);
    syncSlider($('hud-max-x'),$('hud-max-x-value'),hud.maxOffsetX,v=>`${v} px`);
    syncSlider($('hud-max-y'),$('hud-max-y-value'),hud.maxOffsetY,v=>`${v} px`);
    syncSlider($('hud-return-ms'),$('hud-return-ms-value'),hud.returnMs,v=>`${v} ms`);
    syncSlider($('hud-damping'),$('hud-damping-value'),hud.damping,v=>(v/100).toFixed(2));
    syncSlider($('hud-center-x'),$('hud-center-x-value'),Number(hud.centerDx??0),v=>`${v>0?'+':''}${v} px`);
    syncSlider($('hud-center-y'),$('hud-center-y-value'),Number(hud.centerDy??0),v=>`${v>0?'+':''}${v} px`);

    const bsEl=$('hud-boot-style');
    if(bsEl&&Number(bsEl.value)!==Number(hud.bootStyle??0))bsEl.value=String(hud.bootStyle??0);
    if($('hud-glow').checked!==!!hud.glow)$('hud-glow').checked=!!hud.glow;
    if($('hud-eye-sync').checked!==!!hud.eyeSync)$('hud-eye-sync').checked=!!hud.eyeSync;
    if($('hud-impact-glitch').checked!==!!hud.impactGlitch)$('hud-impact-glitch').checked=!!hud.impactGlitch;
    const bdEl=$('hud-battle-damage');
    if(bdEl&&bdEl.checked!==!!hud.battleDamage)bdEl.checked=!!hud.battleDamage;
    const dsEl=$('hud-damage-style');
    if(dsEl&&Number(dsEl.value)!==Number(hud.damageStyle??0))dsEl.value=String(hud.damageStyle??0);
    syncDamageSource(hud.damageStyle??0);
    if($('hud-auto-sleep').checked!==!!hud.autoSleep)$('hud-auto-sleep').checked=!!hud.autoSleep;
    if($('hud-calib-grid').checked!==!!hud.calibGrid)$('hud-calib-grid').checked=!!hud.calibGrid;
    if($('hud-aa-lines').checked!==!!hud.aaLines)$('hud-aa-lines').checked=!!hud.aaLines;
    if($('hud-gestures').checked!==!!hud.gestures)$('hud-gestures').checked=!!hud.gestures;
    if($('hud-profile')&&Number($('hud-profile').value)!==Number(hud.profile??0))$('hud-profile').value=String(hud.profile??0);

    const mOpen=!!hud.manualOpen;
    if(lastManualOpen!==mOpen){
      lastManualOpen=mOpen;
      target=mOpen?1:0;
      syncFaceplateLabels();
    }
    syncHudOpenButton();

    const po=Number(hud.pitchOff??0),ro=Number(hud.rollOff??0);
    const fmtDeg=v=>`${v>=0?'+':''}${v.toFixed(1)}°`;
    setText($('hud-cal-status'),`Offset: P ${fmtDeg(po)} · R ${fmtDeg(ro)}`);
  }
}

function applyLanguage(){
  document.documentElement.lang=lang;
  document.querySelectorAll('[data-i18n]').forEach(el=>{setText(el,t(el.dataset.i18n));});
  document.querySelectorAll('[data-i18n-aria]').forEach(el=>{setAttr(el,'aria-label',t(el.dataset.i18nAria));});
  document.querySelectorAll('[data-i18n-placeholder]').forEach(el=>{setAttr(el,'placeholder',t(el.dataset.i18nPlaceholder));});
  document.querySelectorAll('.preset-pill').forEach(btn=>{
    const p=presets[Number(btn.dataset.preset)];
    setText(btn.querySelector('.preset-label'),t(p.label));
  });
  document.querySelectorAll('.preset-row[data-preset]').forEach(btn=>{
    const p=presets[Number(btn.dataset.preset)];
    setText(btn.querySelector('strong'),t(p.label));
    setText(btn.querySelector('.sub'),t(p.sub));
  });
  document.querySelectorAll('.hud-mode-row').forEach(btn=>{
    const hm=hudModes[Number(btn.dataset.mode)];
    setText(btn.querySelector('strong'),t(hm.label));
    setText(btn.querySelector('.sub'),t(hm.sub));
  });
  $('langDe').classList.toggle('selected',lang==='de');
  $('langEn').classList.toggle('selected',lang==='en');
  setAttr($('languageToggle'),'aria-label',lang==='de'?'Switch to English':'Auf Deutsch wechseln');
  setText($('copy-ota-label'),t(copied?'Kopiert ✓':'Kopieren'));
  syncFaceplateLabels();
  syncHudOpenButton();
  syncConnectionLabels();
  lastStageKey='';
  if(!snapshot){
    setText($('stage-status'),t('Augen aus'));
    setText($('power-caption'),t('Augen einschalten'));
    setText($('light-summary-title'),t('Augen aus'));
    setText($('light-summary-sub'),lang==='en'?'78 % brightness · Startup flicker active':'78 % · Startflackern aktiv');
    setText($('ota-badge'),t('Aus'));
  }else display();
}

function receive(next,start){
  if(!acceptSnapshot(snapshot,next))return;
  snapshot=next;received=performance.now();rtt=received-start;display();enableControls();
  if(next.boot&&next.boot!==clockSyncedBoot&&next.hud&&!next.ota?.busy){
    clockSyncedBoot=next.boot;
    const now=new Date();
    sendHudAction(new URLSearchParams({boot:next.boot,action:'clock',h:now.getHours(),m:now.getMinutes(),s:now.getSeconds()}));
  }
}

async function request(path,options={}){
  const abort=new AbortController(),timeout=setTimeout(()=>abort.abort(),3000);
  try{
    const response=await fetch(path,{cache:'no-store',signal:abort.signal,...options});
    const data=await response.json();
    if(!response.ok){
      const msg=data.ota?.error||(response.status===409?t('Zustand geändert. Bitte erneut bedienen.'):data.error||(lang==='en'?`ESP responded with ${response.status}.`:`ESP antwortet mit ${response.status}.`));
      throw new Error(msg);
    }
    return data;
  }finally{clearTimeout(timeout);}
}

async function poll(){
  if(!busy&&!inFlight){
    inFlight=true;const start=performance.now(),readGeneration=generation;
    try{const next=await request('/api/state');if(generation===readGeneration)receive(next,start);}catch{}finally{inFlight=false;}
  }
  setTimeout(poll,200);
}

async function send(path,body){
  if(!fresh()||busy)return;
  busy=true;generation++;enableControls();const start=performance.now();
  try{receive(await request(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body}),start);setToast('');}
  catch(error){setToast(error.message);display();}
  finally{busy=false;enableControls();}
}

async function sendEyes(changes){
  if(!canControl())return;
  if(busy){
    pendingEyes={...(pendingEyes||{}),...changes};
    if(changes.color)pendingEyes.color=[...changes.color];
    return;
  }
  busy=true;generation++;const start=performance.now();
  try{
    receive(await request('/api/eyes',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:eyeCommand(snapshot,changes)}),start);
    setToast('');
  }catch(error){
    setToast(error.message);display();
  }finally{
    busy=false;
    if(pendingEyes){
      const next=pendingEyes;pendingEyes=null;
      sendEyes(next);
    }else enableControls();
  }
}

function command(changes){return sendEyes(changes);}

async function sendHud(changes){
  if(!canControl()||!snapshot?.hud)return;
  if(busy){pendingHud={...(pendingHud||{}),...changes};return;}
  busy=true;generation++;const start=performance.now();
  try{
    receive(await request('/api/hud',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:hudCommand(snapshot,changes)}),start);
    setToast('');
  }catch(error){
    setToast(error.message);display();
  }finally{
    busy=false;
    if(pendingHud){const next=pendingHud;pendingHud=null;sendHud(next);}
    else enableControls();
  }
}

async function sendHudAction(params){
  if(!fresh()||snapshot?.ota?.busy)return false;
  try{
    const start=performance.now();
    receive(await request('/api/hud/action',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:params}),start);
    setToast('');
    return true;
  }catch(error){setToast(error.message);return false;}
}

const MODE_ORDER_KEY='mark42-hud-mode-order';
function loadModeOrder(){
  const def=hudModes.map(m=>m.id);
  try{
    const saved=JSON.parse(localStorage.getItem(MODE_ORDER_KEY)||'null');
    if(Array.isArray(saved)){
      const valid=saved.map(Number).filter(id=>Number.isInteger(id)&&id>=0&&id<hudModes.length);
      const unique=[...new Set(valid)];
      for(const id of def)if(!unique.includes(id))unique.push(id);
      return unique;
    }
  }catch{}
  return def;
}
function saveModeOrder(){
  const order=[...$('hud-modes').querySelectorAll('.hud-mode-row')].map(el=>Number(el.dataset.mode));
  try{localStorage.setItem(MODE_ORDER_KEY,JSON.stringify(order));}catch{}
}

let modeDrag=null,suppressModeClick=false;
loadModeOrder().forEach(id=>{
  const hm=hudModes[id];
  if(!hm)return;
  const row=document.createElement('button');
  row.type='button';row.className='preset-row hud-mode-row';row.dataset.mode=String(hm.id);
  row.setAttribute('aria-pressed','false');row.style.setProperty('--swatch',hm.swatch);
  row.disabled=true;
  row.innerHTML=`<span class="preset-row-left"><span class="drag-handle" aria-hidden="true">⋮⋮</span><span class="color-orb"></span><span><strong>${t(hm.label)}</strong><span class="sub">${t(hm.sub)}</span></span></span><svg class="preset-check"><use href="#ico-check"/></svg>`;
  row.addEventListener('pointerdown',e=>{
    if(e.pointerType==='mouse'&&e.button!==0)return;
    const onHandle=!!e.target.closest('.drag-handle');
    if(e.pointerType!=='mouse'&&!onHandle)return;
    modeDrag={row,id:e.pointerId,sy:e.clientY,sx:e.clientX,active:onHandle};
    if(onHandle){
      row.classList.add('dragging');
      $('hud-modes').classList.add('hud-modes-dragging');
      try{row.setPointerCapture(e.pointerId);}catch{}
    }
  });
  row.onclick=()=>{
    if(suppressModeClick){suppressModeClick=false;return;}
    sendHud({mode:hm.id});
  };
  $('hud-modes').append(row);
});

window.addEventListener('pointermove',e=>{
  if(!modeDrag||e.pointerId!==modeDrag.id)return;
  if(!modeDrag.active){
    if(Math.hypot(e.clientX-modeDrag.sx,e.clientY-modeDrag.sy)<6)return;
    modeDrag.active=true;
    modeDrag.row.classList.add('dragging');
    $('hud-modes').classList.add('hud-modes-dragging');
    try{modeDrag.row.setPointerCapture(e.pointerId);}catch{}
  }
  const container=$('hud-modes');
  const siblings=[...container.querySelectorAll('.hud-mode-row')].filter(el=>el!==modeDrag.row);
  for(const sib of siblings){
    const r=sib.getBoundingClientRect();
    if(e.clientY<r.top+r.height/2){
      if(modeDrag.row.nextElementSibling!==sib)container.insertBefore(modeDrag.row,sib);
      return;
    }
  }
  if(container.lastElementChild!==modeDrag.row)container.append(modeDrag.row);
});

const endModeDrag=e=>{
  if(!modeDrag||e.pointerId!==modeDrag.id)return;
  if(modeDrag.active){
    modeDrag.row.classList.remove('dragging');
    $('hud-modes').classList.remove('hud-modes-dragging');
    saveModeOrder();
    suppressModeClick=true;
    setTimeout(()=>{suppressModeClick=false;},0);
  }
  modeDrag=null;
};
window.addEventListener('pointerup',endModeDrag);
window.addEventListener('pointercancel',endModeDrag);

for(const id of ['hud-backlight','hud-max-x','hud-max-y','hud-return-ms','hud-damping','hud-center-x','hud-center-y']){
  const el=$(id);
  const startDrag=()=>{draggingSlider=el;};
  const endDrag=()=>{if(draggingSlider===el)draggingSlider=null;};
  el.addEventListener('pointerdown',startDrag);
  el.addEventListener('touchstart',startDrag,{passive:true});
  el.addEventListener('pointerup',endDrag);
  el.addEventListener('pointercancel',endDrag);
  el.addEventListener('touchend',endDrag);
  el.addEventListener('change',endDrag);
}
const bindHudRange=(id,outId,key,fmt)=>{
  const el=$(id);
  el.oninput=e=>{
    const v=Number(e.target.value);
    setText($(outId),fmt(v));
    const min=Number(el.min)||0,max=Number(el.max)||255;
    el.style.setProperty('--level',`${((v-min)/Math.max(1,max-min))*100}%`);
  };
  el.onchange=e=>sendHud({[key]:Number(e.target.value)});
};
bindHudRange('hud-backlight','hud-backlight-value','backlight',v=>`${Math.round(v/255*100)} %`);
bindHudRange('hud-max-x','hud-max-x-value','maxOffsetX',v=>`${v} px`);
bindHudRange('hud-max-y','hud-max-y-value','maxOffsetY',v=>`${v} px`);
bindHudRange('hud-return-ms','hud-return-ms-value','returnMs',v=>`${v} ms`);
bindHudRange('hud-damping','hud-damping-value','damping',v=>(v/100).toFixed(2));
bindHudRange('hud-center-x','hud-center-x-value','centerDx',v=>`${v>0?'+':''}${v} px`);
bindHudRange('hud-center-y','hud-center-y-value','centerDy',v=>`${v>0?'+':''}${v} px`);

$('hud-boot-style').onchange=e=>sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'bootstyle',style:e.target.value}));
$('hud-glow').onchange=e=>sendHud({glow:e.target.checked});
$('hud-eye-sync').onchange=e=>sendHud({eyeSync:e.target.checked});
$('hud-impact-glitch').onchange=e=>sendHud({impactGlitch:e.target.checked});
if($('hud-battle-damage'))$('hud-battle-damage').onchange=e=>sendHud({battleDamage:e.target.checked});
if($('hud-damage-style'))$('hud-damage-style').onchange=e=>{const v=Number(e.target.value);syncDamageSource(v);sendHud({damageStyle:v});};
$('hud-auto-sleep').onchange=e=>sendHud({autoSleep:e.target.checked});
$('hud-calib-grid').onchange=e=>sendHud({calibGrid:e.target.checked});
$('hud-aa-lines').onchange=e=>sendHud({aaLines:e.target.checked});
$('hud-gestures').onchange=e=>sendHud({gestures:e.target.checked});
$('hud-profile').onchange=e=>sendHud({profile:Number(e.target.value)});

$('hud-act-boot').onclick=()=>sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'boot'}));
$('hud-act-open').onclick=toggleFaceplate;
$('hud-act-glitch').onclick=()=>sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'glitch'}));
$('hud-act-lock').onclick=()=>sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'lock'}));
$('hud-act-level').onclick=async()=>{
  if(await sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'level'})))setToast(t('Horizont gespeichert'));
};
$('hud-act-level-reset').onclick=async()=>{
  if(await sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'level-reset'})))setToast(t('Kalibrierung zurückgesetzt'));
};
$('hud-act-ack').onclick=async()=>{
  if(await sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'ack'})))setToast(t('Alarme quittiert'));
};
$('hud-act-alert').onclick=()=>{
  const txt=$('hud-alert-text').value.trim();
  if(!validAlertText(txt)){setToast(t('Nachricht: 1–28 sichtbare ASCII-Zeichen.'));return;}
  sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'alert',text:txt}));
};
document.querySelectorAll('.hud-chip').forEach(btn=>{
  btn.onclick=()=>{
    $('hud-alert-text').value=btn.dataset.alert;
    sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'alert',text:btn.dataset.alert}));
  };
});

presets.forEach((preset,index)=>{
  const pill=document.createElement('button');
  pill.type='button';pill.className='preset-pill';pill.dataset.preset=String(index);
  pill.setAttribute('aria-pressed','false');pill.style.setProperty('--swatch',preset.swatch);
  pill.disabled=true;pill.innerHTML=`<span class="color-orb"></span><span class="preset-label">${t(preset.label)}</span>`;
  pill.onclick=()=>command({color:preset.color});
  $('quick-swatches').append(pill);

  const row=document.createElement('button');
  row.type='button';row.className='preset-row';row.dataset.preset=String(index);
  row.setAttribute('aria-pressed','false');row.style.setProperty('--swatch',preset.swatch);
  row.disabled=true;
  row.innerHTML=`<span class="preset-row-left"><span class="color-orb"></span><span><strong>${t(preset.label)}</strong><span class="sub">${t(preset.sub)}</span></span></span><svg class="preset-check"><use href="#ico-check"/></svg>`;
  row.onclick=()=>command({color:preset.color});
  $('light-presets').append(row);
});

$('power-toggle').onclick=()=>command({on:!snapshot.eyes.on});
$('power-switch-light').onchange=e=>command({on:e.target.checked});
$('startup-flicker').onchange=e=>command({startupFlicker:e.target.checked});

for(const id of ['brightness','brightness-light','white']){
  const el=$(id);
  const startDrag=()=>{draggingSlider=el;};
  const endDrag=()=>{if(draggingSlider===el)draggingSlider=null;};
  el.addEventListener('pointerdown',startDrag);
  el.addEventListener('touchstart',startDrag,{passive:true});
  el.addEventListener('pointerup',endDrag);
  el.addEventListener('pointercancel',endDrag);
  el.addEventListener('touchend',endDrag);
  el.addEventListener('change',endDrag);
}

for(const id of ['brightness','brightness-light']){
  const el=$(id),otherId=id==='brightness'?'brightness-light':'brightness',outId=`${id}-value`,otherOutId=`${otherId}-value`;
  el.oninput=e=>{
    const val=e.target.value,pct=`${Math.round(val/255*100)} %`;
    setText($(outId),pct);setText($(otherOutId),pct);$(otherId).value=val;
    setSliderLevel(el,val);setSliderLevel($(otherId),val);
  };
  el.onchange=e=>command({brightness:Number(e.target.value)});
}

$('white').oninput=e=>{
  setText($('white-value'),`${Math.round(e.target.value/255*100)} %`);
  setSliderLevel($('white'),e.target.value);
};
$('white').onchange=e=>command({color:[...snapshot.eyes.color.slice(0,3),Number(e.target.value)]});

function toggleFaceplate(){
  const nextOpen=(snapshot?.hud&&canControl())?!snapshot.hud.manualOpen:!target;
  target=nextOpen?1:0;
  if(snapshot?.hud)snapshot.hud.manualOpen=nextOpen;
  syncFaceplateLabels();
  syncHudOpenButton();
  if(canControl()&&snapshot?.hud){
    sendHudAction(new URLSearchParams({boot:snapshot.boot,action:'faceplate',open:nextOpen?'1':'0'}));
  }
}

$('face-toggle').onclick=toggleFaceplate;
$('helmet-tap').onclick=toggleFaceplate;

function showTab(tab){
  const map={helmet:'screen-helmet',hud:'screen-hud',light:'screen-light',system:'screen-system'};
  for(const [key,screenId] of Object.entries(map)){
    const show=key===tab;
    setHidden($(screenId),!show);
    $(`nav-${key}`).classList.toggle('selected',show);
    setAttr($(`nav-${key}`),'aria-selected',show);
  }
  window.scrollTo({top:0,behavior:'smooth'});
}

$('nav-helmet').onclick=()=>showTab('helmet');
$('nav-hud').onclick=()=>showTab('hud');
$('nav-light').onclick=()=>showTab('light');
$('nav-system').onclick=()=>showTab('system');

$('languageToggle').onclick=()=>{
  lang=lang==='de'?'en':'de';
  try{localStorage.setItem('mark42-lang',lang);}catch{}
  applyLanguage();
};

$('ota-enable').onclick=()=>{
  const password=$('ota-password').value;
  if(!validOtaPassword(password)){setToast(t('OTA-Passwort: 8–64 sichtbare ASCII-Zeichen ohne Leerzeichen.'));return;}
  const operation=send('/api/ota',new URLSearchParams({boot:snapshot.boot,action:'enable',password}));
  $('ota-password').value='';return operation;
};
$('ota-disable').onclick=()=>send('/api/ota',new URLSearchParams({boot:snapshot.boot,action:'disable'}));

$('copy-ota-cmd').onclick=async()=>{
  const cmd=$('ota-cmd').textContent;
  try{
    if(navigator.clipboard?.writeText) await navigator.clipboard.writeText(cmd);
    else{const tmp=document.createElement('textarea');tmp.value=cmd;document.body.append(tmp);tmp.select();document.execCommand('copy');tmp.remove();}
    copied=true;setText($('copy-ota-label'),t('Kopiert ✓'));
    setTimeout(()=>{copied=false;setText($('copy-ota-label'),t('Kopieren'));},1800);
  }catch{setToast(t('Befehl konnte nicht kopiert werden.'));}
};

setInterval(()=>{
  syncConnectionLabels();
  enableControls();
},200);

const helmetImgs=[],eyeImgs=[],canvas=$('helmet-canvas'),ctx=canvas.getContext('2d'),glowCanvas=document.createElement('canvas');
glowCanvas.width=canvas.width;glowCanvas.height=canvas.height;
const glowCtx=glowCanvas.getContext('2d');
let generation=0;

function smoothstep(e0,e1,x){const tVal=Math.max(0,Math.min(1,(x-e0)/(e1-e0)));return tVal*tVal*(3-2*tVal);}

async function loadFrame(i){
  const load=src=>new Promise((resolve,reject)=>{const image=new Image();image.onload=()=>image.decode().catch(()=>{}).then(()=>resolve(image));image.onerror=()=>reject(new Error(t('Helmbilder konnten nicht geladen werden.')));image.src=src;});
  const [h,e]=await Promise.all([load(`/assets/helmet-${i}.webp`),load(`/assets/eyes-${i}.webp`)]);
  helmetImgs[i]=h;eyeImgs[i]=e;
}

async function loadImages(){
  try{const meta=await request('/assets/images.json');if(meta?.frames)frameCount=meta.frames;}catch{}
  await loadFrame(0);lastDraw='';
  for(let i=1;i<frameCount;i+=2){
    const batch=[loadFrame(i)];
    if(i+1<frameCount) batch.push(loadFrame(i+1));
    await Promise.all(batch);
  }
}

let last=performance.now();
function animate(now){
  const dt=Math.min(now-last,100);last=now;
  const step=dt/700;preview=target>preview?Math.min(target,preview+step):Math.max(target,preview-step);
  const isFaceOpen=preview>0.22;
  if(wasFaceOpen&&!isFaceOpen&&target===0&&snapshot?.eyes?.on&&snapshot.eyes.startupFlicker&&!snapshot.eyes.otaIndicator) previewFlickerAt=now;
  if(wasFaceOpen!==isFaceOpen){wasFaceOpen=isFaceOpen;syncStageStatus();}

  let color='#69d5ff',desiredEye=0,inFlicker=false;
  if(snapshot&&config){
    const ota=!!snapshot.eyes.otaIndicator;
    const phase=phaseAt(snapshot,received,Math.min(now,received+1500),rtt);
    const [r,g,b,w]=duties(snapshot.eyes,config.startup,phase,config.ota).map(v=>v/255);
    const intensity=Math.max(Math.min(r+w,1),Math.min(g+w,1),Math.min(b+w,1));
    const raw=ota?config.ota.color:snapshot.eyes.color;
    const tint=[raw[0]+raw[3],raw[1]+raw[3],raw[2]+raw[3]];
    const tintMax=Math.max(...tint);
    color=tintMax?`rgb(${tint.map(v=>Math.round(v/tintMax*255)).join(',')})`:'#69d5ff';
    desiredEye=intensity;
    if(!ota&&preview>0.05) desiredEye*=1-smoothstep(0.05,0.28,preview);
    const flickerElapsed=now-previewFlickerAt;
    if(!ota&&flickerElapsed>=0&&flickerElapsed<config.startup.durationMs){
      inFlicker=true;
      desiredEye*=envelope({on:true,startupFlicker:true},config.startup,flickerElapsed);
    }
  }
  const damp=1-Math.exp(-0.0075*dt);
  smoothEye+=(desiredEye-smoothEye)*(inFlicker?0.55:damp);
  if(Math.abs(desiredEye-smoothEye)<0.002) smoothEye=desiredEye;

  let idx=Math.round(preview*(frameCount-1));
  while(idx>0&&(!helmetImgs[idx]||!eyeImgs[idx])) idx--;
  const helmet=helmetImgs[idx],eyes=eyeImgs[idx];
  if(helmet&&eyes){
    const eyeKey=Math.round(smoothEye*255);
    const drawKey=`${idx}|${color}|${eyeKey}`;
    if(drawKey!==lastDraw){
      lastDraw=drawKey;
      ctx.clearRect(0,0,canvas.width,canvas.height);
      ctx.drawImage(helmet,0,0,canvas.width,canvas.height);
      if(eyeKey>0){
        glowCtx.globalCompositeOperation='source-over';
        glowCtx.clearRect(0,0,glowCanvas.width,glowCanvas.height);
        glowCtx.drawImage(eyes,0,0,glowCanvas.width,glowCanvas.height);
        glowCtx.globalCompositeOperation='source-in';
        glowCtx.fillStyle=color;
        glowCtx.fillRect(0,0,glowCanvas.width,glowCanvas.height);
        ctx.save();
        ctx.globalAlpha=smoothEye;
        ctx.shadowColor=color;
        ctx.shadowBlur=12;
        ctx.drawImage(glowCanvas,0,0,canvas.width,canvas.height);
        ctx.restore();
      }
    }
  }
  requestAnimationFrame(animate);
}

applyLanguage();
async function init(){
  config=await request('/eyes.json');
  poll();
  loadImages().catch(error=>{setText($('image-status'),error.message);setHidden($('image-status'),false);});
  requestAnimationFrame(animate);
}
init().catch(error=>setToast(error.message));
