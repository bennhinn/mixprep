from kit import *
"""Checked. The final check unrolls, and every line gets its tick."""
CHECKS=[('Level into plug-ins','Right'),('Room on Main','6.6 dB left'),('Lead vocal','Clear'),('Buried stems','None'),('Kick and bass','Even'),('In mono','Holds'),('Left and right','Even'),('Loose ends','None')]
def tick(r=.5,c=MINT):
    e=empty(); obj(disc(r,.3,.1),(clay(c),),parent=e); obj(tube([(-.21,.0,0),(-.06,-.16,0),(-.055,-.163,0),(.23,.17,0)],.055,10),(clay(INK),),(0,0,.32),parent=e); return e
def build():
    st=begin(False); studio((0,0,0),1.0); camera(88,fstop=1.6)
    obj(slab(200,200,.4,.1,.05,2,2),(paper('#eaf6f4'),),(0,0,-.4))
    obj(slab(24,30,.10,.5,.03),(paper('#bfeae5','#97dcd4',angle=80),),(17,3,0),(0,0,-7)); obj(slab(26,16,.10,.5,.03),(paper('#ffd0c2','#ffb09c',angle=20),),(-17,-9,.03),(0,0,9)); obj(slab(20,14,.1,.5,.03),(paper('#ffe6b0','#ffd77f'),),(-15,13,.06),(0,0,-11))
    # the sheet, which rolls open downwards
    W,H=16,15.6; im=Image.new('RGB',(int(W*100),int(H*100))); d=ImageDraw.Draw(im); w,h=im.size
    a,b=np.array([255,240,232.]),np.array([196,236,231.]); g=np.linspace(0,1,h)[:,None]*.55+np.linspace(0,1,w)[None,:]*.45; im=Image.fromarray((a*(1-g[...,None])+b*g[...,None]).astype('u1')); d=ImageDraw.Draw(im); y0,pt=355,137
    for i,(n,v) in enumerate(CHECKS):
        y=y0+i*pt; f=F(56); d.text((250,y),n,font=f,fill=INK,anchor='lm'); f=F(56,True); d.text((w-80,y),v,font=f,fill='#5e4450',anchor='rm')
    im.save(TEX+'sheet6.png'); X0=-3.6*0-0; ox,oy=3.4,.4
    def roll(x,y,f):
        t=keys(f,[(-6,-.8),(34,1.0)],lambda t:outc(t,2)); e=-(t*H/2+.0) if t<1 else -H/2-1
        Y,Z=rolled_back(y,max(e,-H/2-.5),.62) if e>-H/2 else (y,np.zeros_like(y)); return x,Y,Z+.02
    sh=Sheet(W,H,picture(TEX+'sheet6.png',.5,.25),roll,nx=26,ny=150,thick=.06,r=.8,back=paper('#8fd9d1'),loc=(ox,oy,.62))
    obj(slab(W+.5,H+.5,.42,.95,.13),(clay('#fff3ee'),),(ox,oy,.12))
    for i in range(8):
        y=oy+H/2-(y0+i*pt)/100; t0=6+i*4.5; e=tick(.46); 
        def pop(f,e=e,t0=t0,y=y): t=part(f,t0,10); s=max(.001,spring(t,2.4)) if t>0 else .001; e.scale=(s,s,s); e.location=(ox-W/2+1.55,y,.68+2.4*(1-outc(t))); e.rotation_euler=(0,0,math.radians(-120*(1-outc(t))))
        on(pop)
    p=label('ready','Ready to export',W-1.6,1.75,MINT,INK,.80,align='center',heavy=True); v=obj(slab(W-1.6,1.75,.5,.6,.2),(clay(MINT),picture(p,.42,.4)),(ox,0,0))
    @on
    def verdict(f): t=part(f,46,11); s=max(.001,spring(t,1.8)) if t>0 else .001; v.scale=(s,s,s); v.location=(ox,oy+H/2-1.45,.66+3*(1-outc(t)))
    base,ls=letters('Checked.',2.9,clay('#fff6f1'),(-18.3,-5.0,.16),(0,0,0),depth=.6,bevel=.12); pop_letters(ls,14,1.8)
    Sheet(10,6.5,paper('#f3cdf0','#e7a2e2'),lambda x,y,f:curl(x,y,f,10,.8,.56,1.0,0,1),loc=(-17,8.4,.18),rot=(0,0,160),thick=.05); Sheet(7,5,paper('#ffe3a6','#ffc857'),lambda x,y,f:waves(x,y,f,.22,1.5,.10),loc=(17.4,-6.0,.14),rot=(0,0,-12),thick=.05)
    obj(pick(1.8),(clay(SUN),),(-13.4,-7.2,.14),(0,0,-15)); obj(pick(1.8),(clay('#fff3ee'),),(-15.4,-8.0,.14),(0,0,25)); q=knob(1.05,.9,SKY); q.location=(15.0,5.8,.1); obj(coil(11,.5,.32,.1),(clay(CORAL),),(-9.6,10.6,.18),(0,0,-20)); obj(torus(.85,.24),(clay(APRICOT),),(-11.2,5.6,.12)); obj(foam(6,6,4,.4,.7),(paper('#6f8a8c',rough=.9),),(19,11.5,.1),(0,0,18)); obj(stick(13,.26),(paper('#f0c79a',rough=.5),),(-22,-12.6,.4),(0,90,10))
    cu=cursor(1.55); fly(cu,[(-6,(13,8.5,3))]+[(7+i*4.5,((ox-W/2+3.0+(.5 if i%2 else 0)),oy+H/2-(y0+i*pt)/100-.2,2.0)) for i in range(8)]+[(47,(12.6,3.2,2.6)),(60,(15.6,-1.5,2.6)),(76,(16.6,-6.5,2.8))],lean=.6)
    @on
    def cam(f): d=glide(f/72)*.6+f/72*.4; look((mix(-4.3,-4.3,d),mix(.6,0,d),.4),mix(20,9,d),mix(46,56,d),mix(80,87,d),focus=(1,mix(2,0,d),.9))
