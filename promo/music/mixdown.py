"""The film's sound: the stems with their final balance, and the small sounds of what moves.
python mixdown.py [drive]   writes soundtrack.wav next to this file"""
import numpy as np, sys, subprocess
import stems as M, os
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'soundtrack.wav')
from stems import *
N2=int(26*SR); pr={}
for name,x,g,pan,lvl in FILES: pr[name]=(np.nan_to_num(norm(np.nan_to_num(x),1.0))[:,:N2],g,pan)
hp=lambda x,f:np.vstack([filt(c,'high',f,2) for c in x]); lp=lambda x,f:np.vstack([filt(c,'low',f,2) for c in x])
def st2(x,p): 
    if x.shape[0]==2: return x
    a=(p+1)*np.pi/4; return np.vstack([x*np.cos(a),x*np.sin(a)])*1.414
G={'KIK_in_03':.74,'kickout':.24,'SnareTop 120bpm':.56,'hihat_FINAL':.15,'OH L':.20,'OH R':.20,'shkr take2':.07,'808':.40,'Bass DI':.24,'Gtr 1':.20,'EGTR Dbl':.20,'Rhodes_02':.32,'Kalimba_01':.50,'Pad':.17,'SynthStack v2':.38,'LeadVox_01':.42,'BV L':.15,'BV R':.15,'Vox Reverb':.17,'riser+impact':.34}
HP={'Pad':210,'SynthStack v2':240,'LeadVox_01':150,'BV L':220,'BV R':220,'Vox Reverb':260,'Rhodes_02':130,'Gtr 1':220,'EGTR Dbl':220,'Kalimba_01':160,'Bass DI':70,'hihat_FINAL':4000}
kick=np.abs(pr['KIK_in_03'][0][0]); env=np.maximum.reduceat(kick,np.arange(0,N2,240)); e=np.zeros(len(env)); v=0
for i,q in enumerate(env): v=max(q,v*.955); e[i]=v
duck=1-.55*np.clip(np.interp(np.arange(N2),np.arange(len(e))*240,e),0,1)
mix_=np.zeros((2,N2))
for n,(x,g,p) in pr.items():
    y=st2(x,p); y=hp(y,HP[n]) if n in HP else y
    if n in ('808',): y=y*duck**1.4
    if n in ('Bass DI','Rhodes_02'): y=y*duck**.5
    mix_+=G[n]*y
# the opening is as unfinished as the stems: narrow and dull, and it opens up as they get their names
o=lp(mix_,1500); mid=o.mean(0,keepdims=True); t=np.arange(N2)/SR; w=np.clip((t-2.6)/3.2,0,1)**1.5; mix_=mix_*w+(1-w)*(.75*np.vstack([mid,mid])+.25*o)*1.15

# ---- the small sounds
fxs=np.zeros((2,N2)); r=np.random.default_rng(11)
def add(x,sec,g,p=0.): 
    a=(p+1)*np.pi/4; i=int(max(0,sec)*SR); n=min(len(x),N2-i)
    if n>0: fxs[0,i:i+n]+=g*np.cos(a)*1.414*x[:n]; fxs[1,i:i+n]+=g*np.sin(a)*1.414*x[:n]
def paper_(d=.09,f=(900,6000),k=1): tt_=tt(d); return fade(filt(r.standard_normal(len(tt_)),'band',f)*np.exp(-tt_*(34/k)),.002,.02)
def swish(d=.22,f0=700,f1=5200): n=int(d*SR); x=r.standard_normal(n); a=filt(x,'band',(f0,f0*2.4)); b=filt(x,'band',(min(f1/2,9000),f1*1.5)); q=np.arange(n)/n; return fade((a*(1-q)+b*q)*np.sin(np.pi*q)**2,.005,.02)
def tok(f=420,d=.09): q=tt(d); return fade(np.sin(2*np.pi*f*q*(1+.35*np.exp(-q*90)))*np.exp(-q*46)+.25*filt(r.standard_normal(len(q)),'band',(1500,6000))*np.exp(-q*240),.0008,.02)
def press_(): q=tt(.16); return fade(.9*np.sin(2*np.pi*np.cumsum(120+170*np.exp(-q*60))/SR)*np.exp(-q*24)+.35*filt(r.standard_normal(len(q)),'band',(1800,7000))*np.exp(-q*190),.0008,.03)
def pip(f): q=tt(.16); return fade(np.sin(2*np.pi*np.cumsum(f*(1+.5*(1-np.exp(-q*50))))/SR)*np.exp(-q*30),.001,.03)
def tick_(): q=tt(.02); return fade(filt(r.standard_normal(len(q)),'high',3500)*np.exp(-q*420),.0003,.004)
fr=1/24
for k,n in enumerate((.05,.31,.47,.86,1.02,1.37,1.55,1.93,2.12,2.44,2.62)): add(paper_(.14,(700,5200),1.6),n+.02,.55,r.uniform(-.7,.7)); add(swish(.26,500,3000),n-.24,.12,r.uniform(-.6,.6))
for k in range(8): add(swish(.2,900,5200),3+(k*9-2)*fr,.34,.2); add(tok(520+45*k),3+(k*9+5)*fr,.30,.1)
for k in range(20): add(swish(.3,600,3600),6+(8+(k%7)*3.2+(k//7)*1.4)*fr,.13,(k%5-2)/3)
for k in range(8): add(tok(300+38*k,.12),6+(34+2*k+7)*fr,.42,-.4)
for b in (9,18): add(press_(),b+8.5*fr,1.0,-.25)
for k in range(12): 
    for j in range(5): add(tick_(),9+(12+k*2.1+j*2.0)*fr,.16,-.7+k*.12)
for k in range(10): add(swish(.34,800,6500),12+(5+(k%5)*4.5+(k//5)*2.2)*fr,.17,(-.8,-1,.95,-.6,.6,-.6,.6,0,-.9,.9)[k])
for k in range(8): add(pip(float(mtof([74,76,78,81,83,86,88,90][k]))),15+(8+4.5*k)*fr,.34,-.2)
add(press_(),15+51*fr,.6); add(paper_(.7,(500,4200),9),15.0,.30)
for k in range(8): add(tok(260+36*k,.13),18+(17+3*k)*fr,.42,-.6+(k%4)*.4); add(swish(.2,900,5000),18+(12+3*k)*fr,.16,-.6+(k%4)*.4)
for k in range(3): add(tok((330,392,494)[k],.16),21+(9+4.5*k)*fr,.75,-.3)
for k in range(7): add(tok(620+40*k,.06),21+(24+2*k)*fr,.13,k*.1)
for c in (3,6,9,12,15,18,21): add(swish(.36,400,5200),c-.25,.30,0)
mix_+=fxs*.20

# ---- glue, tone and level
def comp(x,th=-16,ratio=2.2,at=.012,re=.16,win=48):
    k=x.shape[1]//win; lev=np.sqrt((x[:,:k*win].reshape(2,k,win)**2).mean((0,2))+1e-12); g=np.zeros(k); q=0; a,b=np.exp(-win/SR/at),np.exp(-win/SR/re)
    for i,l in enumerate(20*np.log10(lev)): over=max(0,l-th)*(1-1/ratio); q=a*q+(1-a)*over if over>q else b*q+(1-b)*over; g[i]=q
    return x*10**(-np.interp(np.arange(x.shape[1]),np.arange(k)*win,g)/20)
mix_=hp(mix_,28); mix_=comp(mix_*.55); mix_+= .30*np.vstack([filt(c,'high',6500,1) for c in mix_])
def limit(x,ceil=.80,look=96,rel=.09):
    pk=np.abs(x).max(0); from scipy.ndimage import maximum_filter1d,uniform_filter1d
    need=np.minimum(1,ceil/np.maximum(maximum_filter1d(pk,2*look+1),1e-9)); c=np.exp(-1/SR/rel); g=np.empty_like(need); q=1.
    step=16; m=need[:len(need)//step*step].reshape(-1,step).min(1); o=np.empty(len(m)); c=np.exp(-step/SR/rel)
    for i,v in enumerate(m): q=v if v<q else 1-(1-q)*c if 1-(1-q)*c<v else v; o[i]=q
    g=np.interp(np.arange(len(need)),np.arange(len(o))*step+step/2,o); g=np.minimum(uniform_filter1d(g,look),1); return np.clip(x*g,-ceil,ceil)
drive=float(sys.argv[1]) if len(sys.argv)>1 else 1.75
mix_=limit(np.tanh(mix_*drive*.8)/.8); mix_[:,-int(1.6*SR):]*=np.linspace(1,0,int(1.6*SR))**1.4
f=(mix_.T*32767+r.uniform(-.5,.5,mix_.T.shape)).astype('<i2')
from scipy.io import wavfile; wavfile.write(OUT,SR,f)
print(subprocess.run(['ffmpeg','-hide_banner','-i',OUT,'-af','ebur128=peak=true','-f','null','-'],capture_output=True,text=True).stderr[-420:]); print('bars',[round(20*np.log10(np.sqrt((mix_[:,int(b*3*SR):int((b+1)*3*SR)]**2).mean())+1e-9),1) for b in range(9)])
