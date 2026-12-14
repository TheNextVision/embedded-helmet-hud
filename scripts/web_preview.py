"""Local-only API simulation; never opens serial ports or performs OTA transfers."""
import http.server,json,time,pathlib,urllib.parse,threading,uuid,os
ROOT=pathlib.Path(__file__).resolve().parents[1]
eye_config=json.loads((ROOT/'web/eyes.json').read_text())
duration=eye_config['startup']['durationMs']
lock=threading.Lock();started=time.monotonic();eye_started=-duration;ota_started=None;demo_until=0
state={'version':2,'simulation':True,'boot':uuid.uuid4().hex[:8],'revision':1,
       'eyes':{'on':False,'startupFlicker':True,'brightness':200,'color':[0,120,255,160],'startupElapsedMs':duration},
       'hud':{'mode':0,'backlight':242,'glow':True,'eyeSync':True,'impactGlitch':True,'battleDamage':False,'damageStyle':0,'bootStyle':0,'manualOpen':False,'autoSleep':False,'maxOffsetX':60,'maxOffsetY':24,'returnMs':380,'damping':105,'centerDx':0,'centerDy':0,'calibGrid':False,'aaLines':True,'gestures':False,'profile':0,'pitchOff':0.0,'rollOff':0.0,'imuOk':False,'tempC':34.2,'fps':40,'freeHeapKb':184,'freeHeapValid':True,'frameMs':18,'frameTimeValid':True,'wifiTxDbm':20,'wifiTxValid':True},
       'faceplate':{'available':False,'position':'unknown'},
       'ota':{'active':False,'busy':False,'seconds':0,'progress':0,'error':''}}
def now_ms():return int((time.monotonic()-started)*1000)
def snapshot():
    global ota_started,demo_until
    elapsed=now_ms()-eye_started
    state['eyes']['startupElapsedMs']=min(duration,elapsed) if state['eyes']['on'] and state['eyes']['startupFlicker'] else duration
    if ota_started is not None:
        seconds=max(0,300-int(time.monotonic()-ota_started))
        state['ota']['seconds']=seconds;state['ota']['active']=seconds>0
    if demo_until:
        state['ota']['progress']=min(100,int((1-(demo_until-time.monotonic())/15)*100))
        if time.monotonic()>=demo_until:
            state['ota'].update(busy=False,active=False,seconds=0);demo_until=0;ota_started=None
    state['eyes']['otaIndicator']=state['ota']['busy']
    state['eyes']['otaPhaseMs']=now_ms()%eye_config['ota']['periodMs']
    return {**state,'now':now_ms()&0xffffffff}
class Preview(http.server.SimpleHTTPRequestHandler):
    def __init__(self,*args,**kwargs):super().__init__(*args,directory=str(ROOT/'web'),**kwargs)
    def reply(self,code,obj):
        raw=json.dumps(obj).encode();self.send_response(code);self.send_header('Content-Type','application/json')
        self.send_header('Cache-Control','no-store');self.send_header('Content-Length',str(len(raw)))
        self.end_headers();self.wfile.write(raw)
    def do_GET(self):
        if self.path=='/api/state':
            with lock:self.reply(200,snapshot())
        else:super().do_GET()
    def do_POST(self):
        global eye_started,ota_started,demo_until
        if self.path=='/api/faceplate':self.reply(501,{'error':'faceplate hardware unconfigured'});return
        if self.path not in ('/api/eyes','/api/hud','/api/hud/action','/api/ota'):self.reply(404,{'error':'not found'});return
        if self.headers.get('Origin') not in (None,'http://'+self.headers.get('Host','')):
            self.reply(403,{'error':'origin'});return
        try:
            length=int(self.headers['Content-Length'])
            if length<1 or length>512 or self.headers.get('Content-Type')!='application/x-www-form-urlencoded':raise ValueError()
            parsed=urllib.parse.parse_qs(self.rfile.read(length).decode(),strict_parsing=True)
            if any(len(v)!=1 for v in parsed.values()):raise ValueError()
            args={k:v[0] for k,v in parsed.items()}
        except (ValueError,KeyError,TypeError):self.reply(400,{'error':'invalid command'});return
        with lock:
            if args.get('boot')!=state['boot']:self.reply(409,{'error':'device restarted'});return
            if self.path=='/api/ota':
                action=args.get('action')
                if action=='enable':
                    password=args.get('password','')
                    if set(args)!={'boot','action','password'} or not 8<=len(password)<=64 or any(not 33<=ord(c)<=126 for c in password):self.reply(400,{'error':'invalid password'});return
                    if state['ota']['active']:self.reply(400,{'error':'OTA already active'});return
                    ota_started=time.monotonic();state['ota'].update(active=True,seconds=300,error='')
                elif action=='simulate-transfer' and set(args)=={'boot','action'} and state['ota']['active']:
                    # Loopback-only QA helper, not present in firmware; never writes an image.
                    demo_until=time.monotonic()+15;state['ota'].update(busy=True,progress=0)
                elif action=='disable' and set(args)=={'boot','action'} and not state['ota']['busy']:
                    ota_started=None;state['ota'].update(active=False,seconds=0,error='')
                else:self.reply(400,{'error':'invalid action'});return
                self.reply(200,snapshot());return
            if self.path=='/api/hud/action':
                act=args.get('action')
                if act=='level':state['hud'].update(pitchOff=12.4,rollOff=-1.8);state['revision']+=1
                elif act=='level-reset':state['hud'].update(pitchOff=0.0,rollOff=0.0);state['revision']+=1
                elif act=='faceplate':state['hud']['manualOpen']=(args.get('open')=='1');state['revision']+=1
                elif act=='ack':
                    if set(args)!={'boot','action'}:self.reply(400,{'error':'invalid ack'});return
                    state['revision']+=1
                elif act=='bootstyle':
                    try:style=int(args.get('style'))
                    except (TypeError,ValueError):style=-1
                    if set(args)!={'boot','action','style'} or not 0<=style<=4:self.reply(400,{'error':'invalid boot style'});return
                    state['hud']['bootStyle']=style;state['revision']+=1
                elif act=='boot':state['hud']['manualOpen']=False;state['revision']+=1
                self.reply(200,snapshot());return
            if state['ota']['busy']:self.reply(423,{'error':'OTA transfer active'});return
            if self.path=='/api/hud':
                try:
                    rev=int(args['revision'])
                    damage_style=state['hud'].get('damageStyle',0)
                    if 'damageStyle' in args:
                        damage_style=int(args['damageStyle'])
                        if not 0<=damage_style<=2:self.reply(400,{'error':'invalid damage style'});return
                    center_dx=state['hud'].get('centerDx',0);center_dy=state['hud'].get('centerDy',0)
                    if 'centerDx' in args:
                        center_dx=int(args['centerDx'])
                        if not -20<=center_dx<=20:self.reply(400,{'error':'invalid centre offset'});return
                    if 'centerDy' in args:
                        center_dy=int(args['centerDy'])
                        if not -12<=center_dy<=12:self.reply(400,{'error':'invalid centre offset'});return
                    calib_grid=state['hud'].get('calibGrid',False)
                    if 'calibGrid' in args:
                        if args['calibGrid'] not in ('0','1'):self.reply(400,{'error':'invalid calibration grid'});return
                        calib_grid=args['calibGrid']=='1'
                    aa_lines=state['hud'].get('aaLines',True)
                    if 'aaLines' in args:
                        if args['aaLines'] not in ('0','1'):self.reply(400,{'error':'invalid AA flag'});return
                        aa_lines=args['aaLines']=='1'
                    gestures=state['hud'].get('gestures',False)
                    if 'gestures' in args:
                        if args['gestures'] not in ('0','1'):self.reply(400,{'error':'invalid gestures flag'});return
                        gestures=args['gestures']=='1'
                    profile=state['hud'].get('profile',0)
                    if 'profile' in args:
                        try:profile=int(args['profile'])
                        except (TypeError,ValueError):self.reply(400,{'error':'invalid profile'});return
                        if not 0<=profile<=3:self.reply(400,{'error':'invalid profile'});return
                    if rev!=state['revision']:self.reply(409,{'error':'state changed'});return
                    state['hud'].update(
                        mode=max(0,min(8,int(args['mode']))),
                        backlight=max(25,min(255,int(args['backlight']))),
                        glow=args['glow']=='1',eyeSync=args['eyeSync']=='1',
                        impactGlitch=args['impactGlitch']=='1',battleDamage=args['battleDamage']=='1',
                        damageStyle=damage_style,
                        centerDx=center_dx,centerDy=center_dy,calibGrid=calib_grid,aaLines=aa_lines,gestures=gestures,profile=profile,
                        autoSleep=args['autoSleep']=='1',
                        maxOffsetX=max(10,min(60,int(args['maxOffsetX']))),
                        maxOffsetY=max(6,min(30,int(args['maxOffsetY']))),
                        returnMs=max(120,min(700,int(args['returnMs']))),
                        damping=max(60,min(150,int(args['damping']))))
                    state['revision']+=1;self.reply(200,snapshot());return
                except (ValueError,KeyError):self.reply(400,{'error':'invalid hud command'});return
            try:
                if set(args)!={'boot','revision','on','startupFlicker','brightness','r','g','b','w'}:raise ValueError()
                for key in ('revision','on','startupFlicker','brightness','r','g','b','w'):
                    if not args[key].isascii() or not args[key].isdigit():raise ValueError()
                levels=[int(args[k]) for k in ('r','g','b','w','brightness')]
                if any(v>255 for v in levels) or args['on'] not in ('0','1') or args['startupFlicker'] not in ('0','1'):raise ValueError()
                rev=int(args['revision'])
            except (ValueError,KeyError):self.reply(400,{'error':'invalid command'});return
            if rev!=state['revision']:self.reply(409,{'error':'state changed'});return
            was_on=state['eyes']['on'];on=args['on']=='1';flicker=args['startupFlicker']=='1'
            if on and not was_on:eye_started=now_ms() if flicker else now_ms()-duration
            if not flicker:eye_started=now_ms()-duration
            state['eyes'].update(on=on,startupFlicker=flicker,brightness=levels[4],color=levels[:4])
            state['revision']+=1;self.reply(200,snapshot())
    def log_message(self,*args):pass
if __name__=='__main__':
    port=int(os.environ.get('WEB_PREVIEW_PORT','8765'))
    print(f'SIMULATION ONLY — http://127.0.0.1:{port}',flush=True)
    http.server.ThreadingHTTPServer(('127.0.0.1',port),Preview).serve_forever()
