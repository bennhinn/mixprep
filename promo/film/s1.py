from kit import *
"""Messy stems? The files as they arrived."""
NOTES=[.05,.31,.47,.86,1.02,1.37,1.55,1.93,2.12,2.44,2.62]
def build():
    st=begin(False); studio((0,0,0),1.0); camera(90,fstop=1.4)
    obj(slab(200,200,.4,.1,.05,2,2),(paper('#f7ebe6'),),(0,0,-.4))
    obj(slab(40,20,.10,.5,.03),(paper('#ffb7a4','#ff9a84',angle=70),),(-5.5,-10.2,.06),(0,0,-6)); obj(slab(22,24,.10,.5,.03),(paper('#cdeee9','#a9e2db',angle=110),),(13,9,.0),(0,0,-16)); obj(slab(18,12,.10,.5,.03),(paper('#ffe0a0','#ffd070'),),(-10,13,.11),(0,0,12)); obj(slab(12,16,.10,.5,.03),(paper('#ecd3f2','#e2b4e4'),),(17,-9,.03),(0,0,21))
    Sheet(9,6,paper('#e7a2e2','#f3cdf0'),lambda x,y,f:curl(x,y,f,9,.75,.55,1.0,0,1),loc=(-15.5,11.5,.24),rot=(0,0,200),thick=.05)
    Sheet(8,5,paper('#7fd3ca','#c9f1ec'),lambda x,y,f:curl(x,y,f,8,.7,.6,1.0,0,2),loc=(16.5,1.5,.24),rot=(0,0,48),thick=.05)
    base,ls=letters('Messy stems?',3.0,clay('#fff6f1'),(-14.6,-10.0,.18),(0,0,-3),depth=.55,bevel=.11)
    rng=np.random.default_rng(5)
    for i,o in enumerate(ls):
        a,b,c=rng.uniform(-1,1,3); t0=2+i*1.7
        def go(f,o=o,a=a,b=b,c=c,t0=t0):
            t=part(f,t0,13); s=max(.001,spring(t,2.2)) if t>0 else .001; o.scale=(s,)*3; o.location=(o['x']+a*.12,o['y']+b*.42,2.6*(1-outc(t))); o.rotation_euler=(0,0,math.radians(c*15+40*c*(1-t)))
        on(go)
    # the files
    order=['KIK_in_03','LeadVox_01','SnareTop 120bpm','kickout','Gtr 1','shkr take2','hihat_FINAL','EGTR Dbl','SynthStack v2','BV L','riser+impact']
    P=[(-9.5,4.4,-24),(2.6,2.6,13),(-4.2,-1.6,8),(8.4,7.8,-31),(9.6,-3.0,29),(-13,-2.6,33),(-1.4,7.4,-6),(5.2,-5.2,-15),(-6.4,9.6,19),(12.6,2.0,-9),(1.0,.4,-29)]
    by={s['raw'].split(' - ')[1][:-4]:s for s in stems()}
    for k,(n,(px,py,pa)) in enumerate(zip(order,P)):
        s=by[n]; w,h=9.4,1.75
        def ex(d,im,px_,s=s): wave(d,s['overview'],int(6.1*px_),int(.35*px_),int(9.0*px_),int(1.4*px_),'#b9a9ad',cols=170)
        img=label('raw'+str(k),n+'.wav',w,h,'#fffaf7','#5e4a52',.56,x=.5,extra=ex); t0=NOTES[k]*24-7; ph=k*1.7; z=.27+.085*k; side=1 if k%2 else -1
        def bend(x,y,f,t0=t0,ph=ph):
            t=f-t0-7; a=.55*math.exp(-max(0,t)*.13) if t>0 else .55; return x,y,a*(1+np.sin(x*.85-f*.42+ph))*.5+(.05+.05*math.sin(f*.05+ph))*((x/4.7)**2)
        q=Sheet(w,h,picture(img,.55,.1),bend,nx=70,ny=14,thick=.05,r=.28,back=paper('#fff3ee'))
        def fall(f,o=q.o,t0=t0,px=px,py=py,pa=pa,z=z,side=side):
            t=part(f,t0,10); u=1-t; o.location=(px+side*3.2*u*u,py+2.2*u,z+17*u*u*(1.4 if t<=0 else 1)); o.rotation_euler=(math.radians(34*u*side),math.radians(-26*u),math.radians(pa+side*46*u)); o.hide_render=t<=0
        on(fall)
    obj(pick(1.8),(clay(SUN),),(-17.6,2.6,.12),(0,0,20)); obj(pick(1.8),(clay(CORAL),),(16.4,-12.0,.22),(0,0,-35)); k=knob(1.0,.85,PERI); k.location=(6.8,13.0,.12); obj(coil(12,.5,.32,.1),(clay('#ff8f73'),),(14.6,-6.4,.22),(0,0,62)); obj(stick(13,.26),(paper('#f0c79a',rough=.5),),(-21.5,-3.5,.35),(0,90,74)); obj(foam(6,6,4,.4,.7),(paper('#8a7f8c',rough=.9),),(20.5,11.5,.1),(0,0,-16)); obj(torus(.85,.24),(clay(MINT),),(-3.4,13.6,.24))
    tube_roll(9,.75,paper('#82c4ee'),loc=(2,17.2,.0),rot=(0,0,-14))
    @on
    def cam(f): d=f/72; look((mix(-1.4,-.8,d),mix(-2.2,-2.6,d),0),mix(-13,-5,d),mix(57,51,d),mix(94,86,d),focus=(-2,-4,.6))
