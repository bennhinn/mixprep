"""The film's soundtrack, as separate stems. 80 BPM: a bar is 3 s, a sixteenth is 0.1875 s.
python stems.py <folder for the stems> <mix.npy>"""
import numpy as np, sys, json
from scipy.signal import butter, sosfilt, fftconvolve, lfilter
SR=48000; DUR=27.0; N=int(SR*DUR); BAR=3.0; S16=BAR/16
rng=np.random.default_rng(7)
T=np.arange(N)/SR
def mtof(m): return 440*2**((np.asarray(m)-69)/12)
def filt(x,kind,f,o=2):
    f=np.asarray(f)/(SR/2); return sosfilt(butter(o,f,kind,output='sos'),x)
def buf(ch=1): return np.zeros((ch,N))
def put(b,x,t,g=1.0,pan=None):
    i=int(round(t*SR)); x=np.atleast_2d(x)
    if i>=N: return
    n=min(x.shape[1],N-i)
    if pan is not None and b.shape[0]==2 and x.shape[0]==1:
        a=(pan+1)*np.pi/4; x=np.vstack([x*np.cos(a)*1.414,x*np.sin(a)*1.414])
    b[:,i:i+n]+=g*x[:,:n]
def tt(d): return np.arange(int(d*SR))/SR
def fade(x,a=.002,r=.01):
    n=x.shape[-1]; e=np.ones(n); k=max(1,int(a*SR)); e[:k]=np.linspace(0,1,k); k=min(n,max(1,int(r*SR))); e[-k:]*=np.linspace(1,0,k)**1.5; return x*e

# ---------------- voices
def kick(big=1.0):
    t=tt(.55); f=46+95*np.exp(-t*26)+260*np.exp(-t*170); x=np.sin(2*np.pi*np.cumsum(f)/SR)*np.exp(-t*7.5)
    x+=.35*filt(rng.standard_normal(len(t)),'high',2500)*np.exp(-t*420); return fade(np.tanh(1.9*x*big)/1.1)
def kickout():
    t=tt(.7); f=42+50*np.exp(-t*18); x=np.sin(2*np.pi*np.cumsum(f)/SR)*np.exp(-t*5); x+=.12*filt(rng.standard_normal(len(t)),'low',400)*np.exp(-t*9); return fade(x)
def snare():
    t=tt(.4); x=.7*np.sin(2*np.pi*np.cumsum(180+90*np.exp(-t*40))/SR)*np.exp(-t*20); n=filt(rng.standard_normal(len(t)),'band',[1400,9500]); x+=.75*n*np.exp(-t*17)
    for d in (0,.011,.022): k=int(d*SR); x[k:]+=.45*(filt(rng.standard_normal(len(t)),'band',[900,3800])*np.exp(-t*90))[:len(t)-k]
    return fade(np.tanh(1.3*x))
def hat(open_=False):
    t=tt(.32 if open_ else .09); m=sum(np.sign(np.sin(2*np.pi*f*t+f)) for f in (3170,4210,5430,6710,8030,9240))/6
    x=filt(.5*m+.6*rng.standard_normal(len(t)),'high',7800,4)*np.exp(-t*(11 if open_ else 62)); return fade(x)
def shaker():
    t=tt(.11); return fade(filt(rng.standard_normal(len(t)),'band',[5200,11000])*np.sin(np.pi*np.clip(t/.1,0,1))**2)
def ks(f,d,damp=.5,bright=.6,mute=0.0):
    """Karplus-Strong string."""
    n=int(d*SR); p=SR/f-.5; P=int(p); e=np.zeros(n); b=rng.uniform(-1,1,P+1); b=lfilter([bright],[1,-(1-bright)],b); b-=b.mean(); e[:len(b)]=b
    fr=p-P; g=damp; a=np.zeros(P+3); a[0]=1; c0,c1=.5*g,.5*g
    a[P-1 if P>1 else P]-=0; a[P]-=c0*(1-fr)+0; a[P+1]-=c1*(1-fr)+c0*fr; a[P+2]-=c1*fr
    x=lfilter([1],a,e); t=np.arange(n)/SR
    return fade(x*np.exp(-t*mute),.0005,.02)
def mallet(f,d=1.6,b=1.0):
    t=tt(d); x=np.sin(2*np.pi*f*t)*np.exp(-t*3.6)+.38*b*np.sin(2*np.pi*f*3.93*t)*np.exp(-t*13)+.14*b*np.sin(2*np.pi*f*9.5*t)*np.exp(-t*40)
    x+=.18*np.sin(2*np.pi*f*2*t)*np.exp(-t*6); k=filt(rng.standard_normal(len(t)),'band',[600,3000])*np.exp(-t*260)*.12
    return fade(x+k,.001,.05)
def rhodes(f,d,v=1.0):
    t=tt(d); e=np.exp(-t*1.5); m=np.sin(2*np.pi*f*t)*1.5*v*np.exp(-t*3.2); tine=.24*v*np.sin(2*np.pi*f*13.98*t)*np.exp(-t*22)
    return fade((np.sin(2*np.pi*f*t+m)+tine)*e*.8+.2*np.sin(2*np.pi*f*.999*t)*e,.003,.08)
def saw(f,t,ph=0): 
    x=(f*t+ph)%1.0; dt=f/SR; y=2*x-1; a=x<dt; b=x>1-dt
    y=np.where(a,y-(2*(x/dt)-(x/dt)**2-1),y); y=np.where(b,y-(((x-1)/dt)**2+2*((x-1)/dt)+1),y); return y
def supersaw(f,d,det=.012,v=7):
    t=tt(d); L=np.zeros(len(t)); R=np.zeros(len(t))
    for i in range(v):
        c=(i-(v-1)/2)/((v-1)/2); s=saw(f*(1+det*c*abs(c)**.3),t,rng.random()); p=(c+1)*np.pi/4*.9+.08; L+=s*np.cos(p); R+=s*np.sin(p)
    return np.vstack([L,R])/v*1.6
VOW={'a':[(800,1.0,90),(1150,.6,110),(2900,.35,170),(3900,.2,220)],'o':[(450,1.0,80),(800,.55,100),(2830,.18,170),(3500,.12,200)],'e':[(400,1.0,70),(1700,.5,110),(2600,.4,160),(3700,.2,200)],'u':[(330,1.0,60),(700,.35,90),(2700,.1,170),(3500,.07,200)]}
def voice(m0,m1,d,v0='o',v1='a',vib=.25,breath=.05):
    t=tt(d); g=1/(1+np.exp(-(t-.045)*110)); mm=m0+(m1-m0)*g+vib*np.sin(2*np.pi*5.6*t)*np.clip((t-.18)/.25,0,1); f=mtof(mm)
    ph=np.cumsum(f)/SR; src=2*(ph%1)-1; src=filt(src,'low',4200,1)+breath*rng.standard_normal(len(t)); out=np.zeros(len(t)); mixv=np.clip(t/max(.08,min(d*.5,.2)),0,1)
    for v,w in ((v0,1-mixv),(v1,mixv)):
        y=np.zeros(len(t))
        for fc,a,bw in VOW[v]:
            r=np.exp(-np.pi*bw/SR); y+=a*lfilter([1-r],[1,-2*r*np.cos(2*np.pi*fc/SR),r*r],src)*6
        out+=y*w
    e=np.minimum(1,t/.018)*np.exp(-t*.9); return fade(out*e,.004,min(.09,d*.4))
def sweep(d,f0,f1,up=True):
    n=int(d*SR); x=rng.standard_normal(n); out=np.zeros(n); B=1024
    zi=None; y1=y2=0.0
    f=f0*(f1/f0)**(np.arange(n)/n); 
    # state-variable filter in blocks, close enough for noise
    lo=bp=0.0; o=np.empty(n); q=.55
    k=2*np.sin(np.pi*np.minimum(f,SR/6.5)/SR)
    for i in range(n):
        lo+=k[i]*bp; hi=x[i]-lo-q*bp; bp+=k[i]*hi; o[i]=bp
    e=(np.arange(n)/n)**2.2 if up else (1-np.arange(n)/n)**2.5
    return fade(o*e*.5,.01,.02)

# ---------------- harmony: one chord for each bar
CH=[[55,59,62,66,69],[57,61,64,66,71],[59,62,66,69,73],[55,59,62,66,69],[57,61,64,66,71],[59,62,66,69,73],[52,55,59,62,66],[50,54,57,61,64]]
ROOT=[31,33,35,31,33,35,28,26]
st={}
def bar(i): return i*BAR
# drums
kin,kout,sn,hh,shk=buf(),buf(),buf(),buf(),buf()
KP={2:[0,10],3:[0,3,10],4:[0,3,7,10],5:[0,3,10],6:[0,3,6,9,12,13,14,15],7:[0]}
for b,p in KP.items():
    for s in p:
        g=.6 if b==6 and s>=12 else 1; put(kin,kick(),bar(b)+s*S16,g); put(kout,kickout(),bar(b)+s*S16,g)
for b in (2,3,4,5): put(sn,snare(),bar(b)+8*S16,1.0)
for s in (4,8,12,14): put(sn,snare(),bar(6)+s*S16,.55+.03*s)
put(sn,snare(),bar(4)+15*S16,.35); put(sn,snare(),bar(7),.9)
for b in (2,3,4,5,6):
    for s in range(16):
        if b==2 and s%2: continue
        v=(.9 if s%4==0 else .42 if s%2==0 else .26)*(1+.12*rng.standard_normal()); put(hh,hat(),bar(b)+s*S16,v)
        put(shk,shaker(),bar(b)+s*S16+.004,(.8 if s%4==2 else .4))
for b,s0 in ((3,14),(4,6),(5,14)):
    for k in range(6): put(hh,hat(),bar(b)+s0*S16+k*S16/3,.2+.07*k)
for b in (3,4,5): put(hh,hat(True),bar(b)+6*S16,.55)
put(hh,hat(True),bar(7),.9)
dr=.5*kin[0]+.9*sn[0]+.7*hh[0]
def room(seed,d=.5): 
    r=np.random.default_rng(seed); t=tt(d); return filt(r.standard_normal(len(t)),'band',[300,9000])*np.exp(-t*11)
ohl=(fftconvolve(dr,room(1))[:N]*.02+.5*hh[0]+.25*sn[0])[None]; ohr=(fftconvolve(dr,room(2))[:N]*.02+.4*np.roll(hh[0],40)+.27*np.roll(sn[0],25))[None]
# low end
sub,bdi=buf(),buf()
def s808(m,d):
    t=tt(d); f=mtof(m)*(1+.6*np.exp(-t*45)); return fade(np.tanh(1.7*np.sin(2*np.pi*np.cumsum(f)/SR))*np.exp(-t*.55),.004,.06)
SP={3:[(0,2.6),(3,6.5),(10,5.6)],4:[(0,2.6),(3,3.6),(7,2.8),(10,5.6)],5:[(0,2.6),(3,6.5),(10,5.6)],6:[(0,5.8),(6,5.6),(12,3.6)],7:[(0,20)]}
for b,p in SP.items():
    for s,l in p: put(sub,s808(ROOT[b]+(0 if b!=7 else 0),l*S16),bar(b)+s*S16)
put(sub,s808(35,1.6),bar(2),.6)
BP=[(0,0),(3,0),(5,12),(7,7),(10,0),(11,12),(13,7),(14,10)]
for b in (3,4,5,6):
    for s,o in BP: put(bdi,ks(float(mtof(ROOT[b]+12+o)),.42,.992,.34,2.2),bar(b)+s*S16,.9 if s in (0,10) else .62)
# guitars: two takes, one for each side
g1,g2=buf(),buf()
for b in (2,3,4,5,6):
    c=CH[b]
    for s in range(16):
        n=c[(s*3+b)%5]+12; m=c[(s*2+1)%5]+12
        if s%4!=1: put(g1,ks(float(mtof(n)),.34,.985,.55,7),bar(b)+s*S16,.8 if s%4==0 else .5)
        if s%4!=2 and b>2: put(g2,ks(float(mtof(m)*1.0015),.34,.985,.5,7),bar(b)+s*S16+.006,.75 if s%4==3 else .5)
# keys
rh=buf(2)
def chord(b,t,d,v=1.0,up=0):
    for k,n in enumerate(CH[b]):
        x=rhodes(float(mtof(n+up)),d,v); put(rh,x,t+k*.012,.5*v,(-.35+.17*k))
for b,(p) in {1:[(0,14)],2:[(0,7),(8,7)],3:[(0,2.5),(3,6),(10,5)],4:[(0,2.5),(3,6),(10,5)],5:[(0,6),(6,4),(10,6)],6:[(0,6),(6,6),(12,4)],7:[(0,26)]}.items():
    for s,l in p: chord(b,bar(b)+s*S16,l*S16*1.05,.95 if s==0 else .75)
trem=np.vstack([1+.22*np.sin(2*np.pi*2.667*T),1-.22*np.sin(2*np.pi*2.667*T)]); rh*=trem
# pad and stack, ducked by the kick
duck=np.ones(N)
for b,p in KP.items():
    for s in p:
        i=int((bar(b)+s*S16)*SR); k=np.arange(int(.33*SR)); e=1-.8*np.exp(-k/SR*9.5); n=min(len(k),N-i); duck[i:i+n]=np.minimum(duck[i:i+n],e[:n])
pad=buf(2)
for b in range(1,8):
    d=BAR*(1.12 if b<7 else 1.7)
    for n in CH[b]: 
        x=supersaw(float(mtof(n)),d,.009); t=tt(d); e=np.clip(t/(.7 if b<3 else .12),0,1)*np.clip((d-t)/(.35 if b<7 else 2.2),0,1); put(pad,x*e,bar(b),.22)
pad=np.vstack([filt(pad[i],'low',1500 if True else 0,2) for i in (0,1)])*duck
stack=buf(2)
for b,p in {3:[0,3,6,10,12,14],4:[0,3,6,7,10,12,14],5:[0,3,10],6:[0,2,4,6,8,10,12,13,14,15],7:[0]}.items():
    for q,s in enumerate(p):
        d=S16*(2.0 if b<7 else 9)*(1 if b!=6 or s<12 else .55)
        for n in CH[b]: 
            x=supersaw(float(mtof(n+12)),d,.013); t=tt(d); put(stack,fade(x*np.exp(-t*(2.4 if b<7 else 1.6)),.003,.04),bar(b)+s*S16,.2*(1 if s in(0,10) else .8))
stack=np.vstack([filt(filt(stack[i],'low',6200,1),'high',220,2) for i in (0,1)])*duck**.6
# mallets: the messy opening, one note for each name that is fixed, and the logo
kal=buf()
random_notes=[(0.05,62),(.31,71),(.47,57),(.86,66),(1.02,73),(1.37,59),(1.55,69),(1.93,64),(2.12,76),(2.44,54),(2.62,67)]
for t,m in random_notes: put(kal,mallet(float(mtof(m+rng.uniform(-.45,.45))),1.1),t,rng.uniform(.35,1.0))
for k in range(8): put(kal,mallet(float(mtof([67,71,74,78,76,81,83,86][k])),1.5),bar(1)+k*2*S16,.75)
for k in range(8): put(kal,mallet(float(mtof([74,78,81,85,83,81,78,85][k])),1.2),bar(2)+k*2*S16,.6)
for k,m in zip((0,2,3,4),(74,78,81,86)): put(kal,mallet(float(mtof(m)),2.6),bar(7)+k*S16,.95)
put(kal,mallet(float(mtof(90)),3.0),bar(7)+7*S16,.6)
# voices
vox=buf()
V=[(3,0,2.4,78,74,'o','a'),(3,3,2.6,74,78,'u','a'),(3,6,3.6,81,81,'o','a'),(3,10,1.8,78,76,'e','a'),(3,12,3.6,74,74,'a','o'),
   (4,0,2.4,76,73,'o','a'),(4,3,2.6,73,76,'u','a'),(4,6,3.6,78,78,'o','e'),(4,10,1.8,76,73,'e','a'),(4,12,3.4,71,73,'a','o'),
   (5,0,2.4,78,74,'o','a'),(5,3,2.6,74,78,'u','a'),(5,6,3.6,83,81,'o','a'),(5,10,5.0,78,78,'e','a'),
   (6,0,5.6,79,78,'o','a'),(6,6,5.6,78,76,'u','a'),(6,12,3.8,76,81,'o','a'),(7,0,12,81,78,'o','a')]
for b,s,l,m0,m1,a,c in V: put(vox,voice(m0-12,m1-12,l*S16,a,c),bar(b)+s*S16)
bvl,bvr=buf(),buf()
for b in (5,6,7):
    d=BAR*1.02 if b<7 else 3.6
    for k,n in enumerate(CH[b][1:]):
        x=voice(n+rng.uniform(-.08,.08),n,d,'u','a',.18,.09); t=tt(d); x*=np.clip(t/.25,0,1); put(bvl if k%2 else bvr,x,bar(b),.5); put(bvr if k%2 else bvl,x,bar(b)+.02,.2)
r=np.random.default_rng(5); tr=tt(2.2); irL,irR=[filt(r.standard_normal(len(tr)),'band',[350,6500])*np.exp(-tr*3.0) for _ in (0,1)]
wet=vox[0]+.4*kal[0]
rev=np.vstack([fftconvolve(wet,irL)[:N],fftconvolve(wet,irR)[:N]])*.018
# risers and hits
fx=buf(2)
put(fx,np.vstack([sweep(3,300,9000),sweep(3,320,8500)]),bar(2),.9); put(fx,np.vstack([sweep(3,300,10000),sweep(3,310,9800)]),bar(6),1.0)
for b in (3,7):
    t=tt(2.4); im=np.tanh(1.6*np.sin(2*np.pi*np.cumsum(38+60*np.exp(-t*9))/SR)*np.exp(-t*2.6)); put(fx,np.vstack([im,im]),bar(b),.7)
    put(fx,np.vstack([sweep(2.2,9000,400,False),sweep(2.2,8800,380,False)]),bar(b),.9)

# ---------------- file name as it arrived, its sound, the gain in the film's own mix, pan, and how wrongly it was recorded
song="01 Midnight Run - "
def norm(x,p): return x*(p/np.max(np.abs(x)))
FILES=[("KIK_in_03",kin,.80,0,.62),("kickout",kout,.40,0,.98),("SnareTop 120bpm",sn,.62,0,.30),("hihat_FINAL",hh,.20,.22,.55),("OH L",ohl,.26,-.9,.42),("OH R",ohr,.26,.9,.40),
 ("shkr take2",shk,.10,-.35,.80),("808",sub,.60,0,.96),("Bass DI",bdi,.30,0,.16),("Gtr 1",g1,.24,-.8,.70),("EGTR Dbl",g2,.24,.8,.28),("Rhodes_02",rh,.36,0,.45),
 ("Kalimba_01",kal,.42,0,.35),("Pad",pad,.24,0,.88),("SynthStack v2",stack,.40,0,.93),("LeadVox_01",vox,.52,0,.22),("BV L",bvl,.17,-.75,.50),("BV R",bvr,.17,.75,.46),("Vox Reverb",rev,.20,0,.65),("riser+impact",fx,.36,0,.75)]
if __name__=="__main__":
    import pathlib, struct
    out=pathlib.Path(sys.argv[1]); out.mkdir(parents=True,exist_ok=True)
    mix=np.zeros((2,N)); parts={}
    for name,x,g,pan,lvl in FILES:
        x=np.nan_to_num(x); y=norm(x,1.0); parts[name]=y
        raw=np.clip(np.round(norm(x,lvl).T*(2**23-1)),-2**23,2**23-1).astype('<i4')[:int(26*SR)]
        b=raw.reshape(-1).view('u1').reshape(-1,4)[:,:3].tobytes(); c=raw.shape[1]
        (out/(song+name+".wav")).write_bytes(b"RIFF"+struct.pack("<I",36+len(b))+b"WAVEfmt "+struct.pack("<IHHIIHH",16,1,c,SR,SR*c*3,c*3,24)+b"data"+struct.pack("<I",len(b))+b)
        a=(pan+1)*np.pi/4; mix+=g*(y if y.shape[0]==2 else np.vstack([y*np.cos(a)*1.414,y*np.sin(a)*1.414]))
    np.save(sys.argv[2],mix.astype('f4')); np.savez_compressed(sys.argv[2].replace('.npy','_parts.npz'),**{k.replace(' ','_').replace('/','_'):v.astype('f4') for k,v in parts.items()})
    print("peak",np.abs(mix).max(), "rms per bar", [round(20*np.log10(np.sqrt((mix[:,int(b*3*SR):int((b+1)*3*SR)]**2).mean())+1e-9),1) for b in range(9)])
