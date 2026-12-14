"""Pack the mobile app and generate the shared one-shot eye sequence. No npm needed."""
import gzip,json,pathlib
ROOT=pathlib.Path(__file__).resolve().parents[1]
def eye_header(config):
    startup=config['startup'];frames=startup['frames']
    assert frames[0][0]==0 and frames[-1]==[startup['durationMs'],1]
    assert all(0<=v<=1 for _,v in frames)
    assert all(a[0]<b[0] for a,b in zip(frames,frames[1:]))
    lines=['// Generated from web/eyes.json by scripts/pack_web.py.','#pragma once','#include <cstdint>',
           'namespace eyes {','struct StartupFrame { uint32_t atMs; float level; };',
           f'constexpr uint32_t kStartupDurationMs = {startup["durationMs"]};',
           'constexpr StartupFrame kStartupFrames[] = {']
    lines += ['    {%d, %.8ff},'%(at,level) for at,level in frames]
    ota=config['ota']
    return '\n'.join(lines+['};',f'constexpr uint32_t kOtaPeriodMs = {ota["periodMs"]};',
        'constexpr float kOtaMinimum = %.8ff;'%ota['minimum'],
        f'constexpr uint8_t kOtaBrightness = {ota["brightness"]};',
        'constexpr uint8_t kOtaColor[] = {'+','.join(map(str,ota['color']))+'};','}'])+'\n'
def pack():
    config=json.loads((ROOT/'web/eyes.json').read_text(encoding='utf-8'))
    (ROOT/'src/mask/eyes/eyes_sequence_generated.hpp').write_text(eye_header(config),encoding='utf-8')
    data=ROOT/'data';data.mkdir(exist_ok=True)
    expected=set();manifest=[]
    for source in sorted((ROOT/'web').rglob('*')):
        if not source.is_file():continue
        relative=source.relative_to(ROOT/'web');target=data/(str(relative)+'.gz')
        target.parent.mkdir(parents=True,exist_ok=True)
        raw=source.read_bytes();target.write_bytes(gzip.compress(raw,compresslevel=9,mtime=0))
        expected.add(target.resolve())
        manifest.append({'path':'/'+relative.as_posix(),'raw':len(raw),'gzip':target.stat().st_size})
    # Only stale generated gzip files inside this project's data root are removed.
    for old in data.rglob('*.gz'):
        resolved=old.resolve();assert resolved.is_relative_to(data.resolve())
        if resolved not in expected:old.unlink()
    (ROOT/'web-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    total=sum(x['gzip'] for x in manifest)
    assert total<1024*1024,'Mobile asset budget: 1 MiB'
    print(f'{len(manifest)} offline mobile assets: {total:,} bytes (budget 1 MiB)')
if __name__=='__main__':pack()
