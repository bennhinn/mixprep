from kit import *
"""Ready to mix. One press on Export, and every group gets its own folder."""
G=['Drums','Percussion','Bass','Guitars','Keys','Synths','Vocals','FX']
def build():
    st=begin(False); studio((0,1,0),1.0); camera(85,fstop=1.7); ss=stems()
    obj(slab(200,200,.4,.1,.05,2,2),(paper('#fbf0ea'),),(0,0,-.4))
    obj(slab(40,16,.10,.5,.03),(paper('#ffc0af','#ff9d87',angle=10),),(-2,-12,.0),(0,0,-5)); obj(slab(26,26,.10,.5,.03),(paper('#d4d7fa','#bcc1f5'),),(20,10,.03),(0,0,-12)); obj(slab(26,20,.10,.5,.03),(paper('#c9efe9','#a4e0d9'),),(-19,12,.06),(0,0,9)); obj(slab(16,12,.1,.5,.03),(paper('#ffe6b0','#ffd77f'),),(26.5,-13.5,.09),(0,0,17))
    press=8
    p=label('export','Export 20 stems',13.6,3.0,CORAL,'#5c1a0b',1.36,align='center',heavy=True); bt=obj(slab(13.6,3.0,1.15,1.49,.5),(clay(CORAL),picture(p,.42,.5)),(-8.4,-8.0,.12))
    @on
    def pushed(f): d=math.sin(math.pi*part(f,press-3,8)); bt.scale=(1+.03*d,1+.03*d,1-.55*d)
    for k,g in enumerate(G):
        m=[s for s in ss if s['group']==g]; c,ink='#'+m[0]['clay'],'#'+m[0]['ink']; x=-12.9+(k%4)*8.6; y=6.9-(k//4)*7.2; t0=press+4+k*3.0; W,H=7.4,5.2; e=empty()
        back=blend(c,'#000000',.10); obj(slab(W,H,.22,.5,.09),(clay(back),),(0,0,0),parent=e); obj(slab(3.0,1.2,.19,.4,.08),(clay(back),),(-W/2+1.5,H/2+.18,0),parent=e)
        cs=[]
        for q,s in enumerate(m[:3][::-1]):
            a,b=clip_pictures(f'ex{k}{q}',s['overview'],6.2,1.0,'#'+s['clay'],'#'+s['ink'],px=120,x0=.3); cs.append((q,obj(slab(6.2,1.0,.30,.49,.13),(clay(blend('#'+s['clay'],'#ffffff',.25)),picture(a,.42,.35,bump=b)),(0,0,0),parent=e)))
        lab=label('fold'+str(k),f"{k+1:02d} {g}",W,H-1.3,c,ink,.80,x=.5,heavy=True); fr=empty((0,-H/2,.30),parent=e); obj(slab(W,H-1.3,.24,.5,.10),(clay(c),picture(lab,.42,.35)),(0,(H-1.3)/2,0),parent=fr)
        def go(f,e=e,x=x,y=y,t0=t0,fr=fr,cs=cs,H=H,k=k):
            t=part(f,t0-3,11); s_=max(.001,spring(t,1.5)) if t>0 else .001; e.scale=(s_,)*3; e.location=(mix(-8.4,x,outc(t)),mix(-8,y,outc(t)),.14+3.2*math.sin(math.pi*clamp(t))*(1-t)); e.rotation_euler=(0,0,math.radians(14*(1-outc(t))*(-1 if k%2 else 1)))
            fr.rotation_euler=(math.radians(34*(1-spring(part(f,t0+11,12),1.6))+5),0,0)
            for q,o in cs: u=part(f,t0+3+q*2.2,11); o.location=(.12*(q-1),mix(9,1.15+.5*(2-q)*0-.62*(q)+1.0,outc(u)),.24+.05*q+4.5*(1-outc(u))+0); o.hide_render=u<=0; o.rotation_euler=(math.radians(-24*(1-outc(u))),0,0)
        on(go)
    base,ls=letters('Ready to mix.',2.6,clay('#fff6f1'),(.2,-9.2,.16),(0,0,0),depth=.55,bevel=.11); pop_letters(ls,28,1.5)
    obj(pick(1.8),(clay(MINT),),(-16.4,-5.2,.14),(0,0,-15)); q=knob(1.05,.9,PERI); q.location=(-17.8,-8.6,.12); obj(torus(.85,.24),(clay(SUN),),(-15.4,-11.6,.16)); obj(coil(12,.5,.32,.1),(clay('#8f8cff'),),(21.5,1.0,.14),(0,0,75)); obj(foam(7,7,4,.4,.7),(paper('#8a7f8c',rough=.9),),(-24,3.0,.1),(0,0,14)); tube_roll(12,.8,paper('#e7a2e2'),loc=(10,14.8,.05),rot=(0,0,-7)); Sheet(10,6,paper('#ffd06b','#ffe3a6'),lambda x,y,f:curl(x,y,f,10,.8,.55,1.0,0,1),loc=(-16.5,14.2,.2),rot=(0,0,176),thick=.05)
    cu=cursor(1.9); fly(cu,[(-8,(3,-13,3.6)),(press-3,(-5.4,-8.9,1.95)),(press+5,(-5.4,-8.9,1.95)),(34,(3,-3.6,3.4)),(74,(19.6,-3.6,3.2))],press=[press+1])
    @on
    def cam(f): g=keys(f,[(0,0.),(9,.05),(40,1.),(72,1.1)]); look((mix(-7.4,.6,g),mix(-6.6,-.6,g),.4),mix(-24,4,g),mix(42,58,g),mix(37,90,g),focus=(mix(-6,.5,g),mix(-8,-1,g),1)); st.cam.data.dof.aperture_fstop=mix(.9,2.4,clamp(g))
