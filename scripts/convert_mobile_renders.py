"""Convert Blender's generated PNG assets to compact alpha WebP files."""
from PIL import Image, ImageFilter
import pathlib,json,math
root=pathlib.Path(__file__).resolve().parents[1]
out=root/'web/assets';out.mkdir(exist_ok=True)
FRAMES=21
for old in [*out.glob('helmet-*.webp'),*out.glob('eyes-*.webp')]:
    old.unlink()
for frame in range(FRAMES):
    helmet=Image.open(root/f'.pio/mobile-renders/helmet-{frame}.png').convert('RGBA')
    eyes=Image.open(root/f'.pio/mobile-renders/eyes-{frame}.png').convert('RGBA')
    gray=Image.new('RGBA',helmet.size,(54,60,68,0))
    gray.putalpha(eyes.getchannel('A'))
    helmet=Image.alpha_composite(helmet,gray)
    helmet.save(out/f'helmet-{frame}.webp',format='WEBP',quality=82,method=6,lossless=False)
    eyes.save(out/f'eyes-{frame}.webp',format='WEBP',quality=82,method=6,lossless=True)
(out/'images.json').write_text(json.dumps({'frames':FRAMES,'width':600,'height':720,
    'source':'AI_eigenerHelm-45_Satiniert_Bereinigt.blend','renderer':'Blender Cycles, original geometry; mobile red/gold PBR finish',
    'motion':'Release outward, lift upward and slide back with slight tilt; visual approximation, not calibrated servo kinematics.'},indent=2))

def build_app_icon():
    size=180
    bg=Image.new('RGBA',(size,size),(3,11,16,255))
    px=bg.load()
    cx,cy=size/2,size*0.46
    for y in range(size):
        for x in range(size):
            d=min(1.0,math.hypot(x-cx,y-cy)/(size*0.62))
            t=(1.0-d)**1.8
            px[x,y]=(int(3+11*t),int(11+40*t),int(16+66*t),255)
    helmet=Image.open(root/'.pio/mobile-renders/helmet-0.png').convert('RGBA')
    eyes=Image.open(root/'.pio/mobile-renders/eyes-0.png').convert('RGBA')
    bbox=helmet.getbbox()
    if bbox:
        helmet=helmet.crop(bbox)
        eyes=eyes.crop(bbox)
    scale=min(156/helmet.width,156/helmet.height)
    nw,nh=max(1,round(helmet.width*scale)),max(1,round(helmet.height*scale))
    helmet=helmet.resize((nw,nh),Image.LANCZOS)
    eyes=eyes.resize((nw,nh),Image.LANCZOS)
    ox,oy=(size-nw)//2,(size-nh)//2
    bg.alpha_composite(helmet,(ox,oy))
    alpha=eyes.getchannel('A')
    halo=Image.new('RGBA',(nw,nh),(73,201,255,0))
    halo.putalpha(alpha)
    halo=halo.filter(ImageFilter.GaussianBlur(3.5))
    core=Image.new('RGBA',(nw,nh),(215,246,255,0))
    core.putalpha(alpha)
    bg.alpha_composite(halo,(ox,oy))
    bg.alpha_composite(core,(ox,oy))
    icon_path=root/'web/apple-touch-icon.png'
    bg.convert('RGB').save(icon_path,format='PNG',optimize=True)
    print(icon_path.stat().st_size,'bytes app icon')

build_app_icon()
print(sum(p.stat().st_size for p in out.glob('*.webp')),'bytes of rendered WebP assets')
