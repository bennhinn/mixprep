from kit import *
from s4 import dark_desk
"""Panned. Everything starts in the middle and finds its place."""
def build():
    st=begin(True); studio((0,0,0),1.0); camera(80,fstop=1.5); dark_desk(); env=Env(); ss=stems(); idx={s['name']:i for i,s in enumerate(ss)}
    obj(slab(24,30,.12,.5,.04),(gloss('#1b5f9c',.35,.5),),(-22,6,0),(0,0,13)); obj(slab(24,30,.12,.5,.04),(gloss('#8a3f83',.35,.5),),(23,2,.03),(0,0,-11)); obj(slab(26,12,.12,.5,.04),(gloss('#1d7a73',.35,.5),),(3,15,.06),(0,0,5))
    show=['Hi-Hat','Overhead L','Overhead R','Shaker 2','Kalimba','Electric Guitar Double','Guitar 1','Rhodes','Backing Vocal L','Backing Vocal R']; n=len(show); P=1.42; LEN=15.5; cx=4.2
    obj(slab(29,n*P+1.0,.45,1.0,.14),(gloss('#40283c',.16,1.),),(0,0,.12)); z=.57; R=LEN/2-.62
    for k,nm in enumerate(show):
        s=ss[idx[nm]]; i=idx[nm]; y=((n-1)/2-k)*P; c,ink='#'+s['clay'],'#'+s['ink']; t0=5+(k%5)*4.5+(k//5)*2.2
        p=label('pn'+str(k),nm,9.0,1.06,c,ink,.52,x=.5,heavy=True); obj(slab(9.0,1.06,.34,.46,.13),(clay(c),picture(p,.42,.4)),(-9.2,y,z))
        obj(slab(LEN,.92,.08,.45,.03),(clay('#150b13'),),(cx,y,z)); obj(slab(.08,.5,.1,.03,.01),(clay('#8d6f80'),),(cx,y,z))
        bar=obj(slab(1,.26,.09,.02,.01),(glow(c,2.6),),(cx,y,z+.05)); ball=obj(slab(1.12,1.12,.62,.555,.26,seg=16,bseg=7),(clay(c,.34,.6),),(cx,y,z+.09))
        wide=nm=='Rhodes'
        def go(f,ball=ball,bar=bar,s=s,t0=t0,y=y,i=i,wide=wide):
            t=part(f,t0,17); g=spring(t,1.1) if t>0 else 0; x=clamp(s['pan'],-1,1)*R*min(g,1.0 if abs(s['pan'])>.9 else 2); pulse=clamp((env.at(i,12+f/24,'pk')+s['trim']+26)/26); up=math.sin(math.pi*t)
            ball.location=(cx+x,y,z+.09+.55*up); q=1+.10*pulse; ball.scale=(q*(1+.18*up),q,q)
            half=(R*spring(t,.6) if t>0 else .01) if wide else abs(x)/2; m=0 if wide else x/2; bar.scale=(max(.001,half*2),1,1); bar.location=(cx+m,y,z+.05); bar.hide_render=half<.02
        on(go)
    for t_,x in (('L',cx-LEN/2+.55),('R',cx+LEN/2-.55)): b,l=letters(t_,1.5,clay('#fff0ea'),(x,n*P/2+.95,.12),depth=.4,bevel=.08,align='center')
    base,ls=letters('Panned.',3.1,clay('#fff0ea'),(0,-11.3,.12),(0,0,0),depth=.6,bevel=.12,align='center')
    for i,o in enumerate(ls):      # the word comes together from both sides
        def go(f,o=o,i=i): t=part(f,14+abs(i-3)*2.2,18); g=1-outc(t,4); o.location=(o['x']+(i-3+.01)*7*g,o['y'],0); o.rotation_euler=(0,0,math.radians(-(i-3)*22*g)); s_=max(.001,min(1,t*5)); o.scale=(s_,)*3
        on(go)
    obj(coil(12,.5,.32,.1),(gloss('#ff8f73',.15),),(-17.6,-6.4,.14),(0,0,72)); obj(pick(1.8),(gloss('#ffc857',.1),),(17.6,-7.4,.16),(0,0,20)); obj(pick(1.8),(gloss('#6fd0c7',.1),),(19.4,-6.0,.16),(0,0,-30)); q=knob(1.2,1.0,PERI); q.location=(-14,10.2,.12); q=knob(.9,.8,CORAL); q.location=(-11.4,10.9,.12); obj(torus(.95,.27),(gloss('#6fd0ff',.15),),(18.6,8.6,.18)); obj(foam(8,8,5,.4,.8),(paper('#1b1220',rough=.9),),(21.5,1.2,.12),(0,0,-9))
    tube_roll(11,.8,gloss('#b14a33',.25),loc=(-14,-10.4,.1),rot=(0,0,-17)); Sheet(10,6,gloss('#2b8f88',.25,.7),lambda x,y,f:curl(x,y,f,10,.8,.55,1.0,0,1),loc=(13.5,12.4,.2),rot=(0,0,14),thick=.05,back=gloss('#1d6a73',.25))
    cu=cursor(1.8); fly(cu,[(-4,(13,-9,3.4)),(8,(cx+1,4.8,2.4)),(24,(-2.5,3.4,2.4)),(40,(9.5,-1.4,2.6)),(56,(-1.5,-4.2,2.6)),(74,(3,-6,3))])
    @on
    def cam(f): d=glide(f/72)*.7+f/72*.3; look((mix(.4,0,d),mix(-2.7,-2.4,d),.4),mix(20,-8,d),mix(42,54,d),mix(69,78,d),focus=(mix(2,0,d),mix(2,-3,d),.8))
