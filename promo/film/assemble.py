"""Frames and sound to a film. python assemble.py <frames dir> <out.mp4> <w> <h> [step] [crf]"""
import sys,os,subprocess,numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
from concurrent.futures import ThreadPoolExecutor
d,out,W,H=sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4]); step=int(sys.argv[5]) if len(sys.argv)>5 else 1; crf=sys.argv[6] if len(sys.argv)>6 else '16'
SHOTS=[('s%d'%i,72) for i in range(1,8)]+[('s8',120)]; DARK={'s4','s5'}
EXT='jpg' if any(x.endswith('.jpg') for x in os.listdir(d)) else 'png'
def path(s,f):
    f=min(f,73 if s=='s8' else 71); f-=f%step
    while f>0 and not os.path.exists(f'{d}/{s}_{f:03d}.{EXT}'): f-=1
    return f'{d}/{s}_{f:03d}.{EXT}'
yy,xx=np.mgrid[0:H,0:W]; vig=((xx/W-.5)**2*1.1+(yy/H-.5)**2*1.1)[...,None]
rng=np.random.default_rng(1); GR=[rng.normal(0,1,(H,W,1)).astype('f4') for _ in range(5)]
import cv2; cv2.setNumThreads(1)
from functools import lru_cache
@lru_cache(24)
def raw(p): x=cv2.imread(p)[:,:,::-1].astype('f4'); return x,cv2.cvtColor(np.clip(x,0,255).astype('u1'),cv2.COLOR_RGB2GRAY)
def calm(s,f):
    """The frame averaged with its neighbours moved to where it is, only where they agree: takes the shimmer out and leaves edges alone."""
    p=path(s,f); x,g=raw(p); acc=x.copy(); w=np.ones(g.shape,'f4'); h,k=g.shape; gx,gy=np.meshgrid(np.arange(k,dtype='f4'),np.arange(h,dtype='f4')); dis=cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_FAST); bx=cv2.GaussianBlur(x,(0,0),1.2)
    for q in (path(s,max(f-1,0)),path(s,f+1)):
        if q==p: continue
        y,gg=raw(q); fl=dis.calc(g,gg,None); y=cv2.remap(y,gx+fl[...,0],gy+fl[...,1],cv2.INTER_CUBIC,borderMode=cv2.BORDER_REPLICATE); d=np.abs(cv2.GaussianBlur(y,(0,0),1.2)-bx).max(2); a=np.exp(-(d/5.)**2); acc+=y*a[...,None]; w+=a
    return Image.fromarray(np.clip(acc/w[...,None]+.5,0,255).astype('u1'))
def frame(a):
    n,s,f=a; im=calm(s,f) if step==1 else Image.open(path(s,f)).convert('RGB'); up=im.size!=(W,H)
    if up: im=im.resize((W,H),Image.LANCZOS)
    x=np.asarray(im).astype('f4')/255
    if up: x=x+.35*(x-gaussian_filter(x,(W/1600,W/1600,0)))
    # light spills a little from what glows
    q=np.asarray(im.resize((W//4,H//4),Image.BILINEAR)).astype('f4')/255; k=np.clip(q-(.62 if s in DARK else .93),0,1); b=gaussian_filter(k,(W/260,W/260,0))*.6+gaussian_filter(k,(W/90,W/90,0))*.5; b=np.asarray(Image.fromarray((np.clip(b,0,1)*255).astype('u1')).resize((W,H),Image.BICUBIC)).astype('f4')/255
    x=1-(1-np.clip(x,0,1))*(1-b*(1.1 if s in DARK else .25)); x=x*(1-vig*(.34 if s in DARK else .10)); x=x+GR[n%5]*(.0055 if s in DARK else .0035)
    return (np.clip(x,0,1)*255+.5).astype('u1').tobytes()
if __name__!='__main__': raise SystemExit
jobs=[]; n=0
for s,L in SHOTS:
    for f in range(L): jobs.append((n,s,f)); n+=1
p=subprocess.Popen(['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W}x{H}','-r','24','-i','-','-i',os.path.dirname(os.path.abspath(__file__))+'/../music/soundtrack.wav','-vf','scale=out_color_matrix=bt709:out_range=tv,format=yuv420p','-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709','-c:v','libx264','-preset','slow' if H>=1080 else 'fast','-crf',crf,'-c:a','aac','-b:a','256k','-movflags','+faststart','-shortest',out],stdin=subprocess.PIPE)
with ThreadPoolExecutor(4) as ex:
    for i in range(0,len(jobs),24):
        for b in ex.map(frame,jobs[i:i+24]): p.stdin.write(b)
p.stdin.close(); p.wait(); print(out,os.path.getsize(out)//1024,'KB')
