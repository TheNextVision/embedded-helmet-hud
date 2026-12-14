export const damageSources = [
  'SRC: MARK XLVI // CIVIL WAR',
  'SRC: MARK XLII // IRON MAN 3',
  'SRC: MARK L // INFINITY WAR'
];
export function envelope(eyes,sequence,elapsedMs) {
  if (!eyes.on) return 0;
  if (!eyes.startupFlicker || elapsedMs>=sequence.durationMs) return 1;
  if (elapsedMs<=sequence.frames[0][0]) return sequence.frames[0][1];
  for (let i=1;i<sequence.frames.length;++i) {
    const [t1,v1]=sequence.frames[i];
    if (elapsedMs<=t1) {
      if (elapsedMs===t1) return v1;
      const [t0,v0]=sequence.frames[i-1];
      const u=(elapsedMs-t0)/Math.max(1,t1-t0);
      return v0+(v1-v0)*u;
    }
  }
  return 1;
}
export function duties(eyes,sequence,elapsedMs,ota) {
  const pulse=eyes.otaIndicator?ota.minimum+(1-ota.minimum)*(.5+.5*Math.sin((elapsedMs%ota.periodMs)/ota.periodMs*2*Math.PI)):envelope(eyes,sequence,elapsedMs);
  const master=pulse*(eyes.otaIndicator?ota.brightness:eyes.brightness)/255;
  return (eyes.otaIndicator?ota.color:eyes.color).map(level=>{const v=Math.floor(level*master+.5);return Math.floor((v*v+127)/255);});
}
export function acceptSnapshot(current,next) {
  return !current || current.boot!==next.boot || next.revision>=current.revision;
}
export function phaseAt(snapshot,receivedAt,now,rtt) {
  return (snapshot.eyes.otaIndicator?snapshot.eyes.otaPhaseMs:snapshot.eyes.startupElapsedMs)+Math.max(0,now-receivedAt)+rtt/2;
}
export function eyeCommand(snapshot,changes) {
  const eyes={...snapshot.eyes,...changes};const [r,g,b,w]=eyes.color;
  return new URLSearchParams({boot:snapshot.boot,revision:snapshot.revision,
    on:Number(eyes.on),startupFlicker:Number(eyes.startupFlicker),brightness:eyes.brightness,r,g,b,w});
}
export function validOtaPassword(value) {return /^[\x21-\x7e]{8,64}$/.test(value);}
export function hudCommand(snapshot,changes) {
  const hud={...snapshot.hud,...changes};
  return new URLSearchParams({
    boot:snapshot.boot,revision:snapshot.revision,
    mode:hud.mode,backlight:hud.backlight,
    glow:Number(!!hud.glow),eyeSync:Number(!!hud.eyeSync),
    impactGlitch:Number(!!hud.impactGlitch),battleDamage:Number(!!hud.battleDamage),
    damageStyle:hud.damageStyle??0,
    centerDx:hud.centerDx??0,centerDy:hud.centerDy??0,calibGrid:Number(!!hud.calibGrid),
    aaLines:Number(!!hud.aaLines),gestures:Number(!!hud.gestures),
    profile:hud.profile??0,
    autoSleep:Number(!!hud.autoSleep),
    maxOffsetX:hud.maxOffsetX,maxOffsetY:hud.maxOffsetY,
    returnMs:hud.returnMs,damping:hud.damping
  });
}
export function validAlertText(value) {return /^[\x20-\x7e]{1,28}$/.test(value);}
