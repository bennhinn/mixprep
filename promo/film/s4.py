from kit import *
"""Levelled. The meters start uneven; one press on Set levels turns every trim until each meter meets its arrow."""
SEC=9.0
def dark_desk():
    obj(slab(240,240,.4,.1,.05,2,2),(ribbed('#2a1c30',2.4,.45,.55),),(0,0,-.4))
def build():
    st=begin(True); studio((0,2,0),1.0); camera(80,fstop=1.6); dark_desk(); env=Env()
    obj(slab(34,20,.12,.5,.04),(gloss('#8a3f83',.35,.5),),(-24,15,0),(0,0,18)); obj(slab(26,30,.12,.5,.04),(gloss('#1d7a73',.35,.5),),(33,9,.03),(0,0,-14)); obj(slab(30,14,.12,.5,.04),(gloss('#b14a33',.35,.5),),(-14,-15,.06),(0,0,-7)); obj(slab(20,12,.12,.5,.04),(ribbed('#3b2a55',2.4,.6,.4),),(20,-15,.02),(0,0,12))
    show=['Kick In','Kick Out','Snare Top','Hi-Hat','Shaker 2','Kalimba','Bass DI','808','Guitar 1','Rhodes','Synth Stack','Lead Vocal']; ss=stems(); idx={s['name']:i for i,s in enumerate(ss)}
    W=2.5; n=len(show); H=14.5; x0=-(n-1)*W/2
    obj(slab(n*W+1.1,H+1.3,.45,1.0,.14),(gloss('#40283c',.16,1.),),(0,0,.12)); z=.57
    lane_top,lane_bot=2.4,-4.6; L=lane_top-lane_bot; yy=lambda db: lane_top-place_of(db)*L
    press=9
    for k,nm in enumerate(show):
        s=ss[idx[nm]]; i=idx[nm]; x=x0+k*W; c,ink='#'+s['clay'],'#'+s['ink']; t0=press+3+k*2.1
        obj(slab(W-.16,H,.12,.42,.05),(gloss(blend(PLUM2,c,.30),.3,.5),),(x,0,z)); zz=z+.12
        # trim
        kn=knob(.72,.62,MINT,INK); kn.location=(x-.02,5.95,zz)
        def turn(f,kn=kn,t0=t0,tr=s['trim']): t=part(f,t0,14); kn.rotation_euler=(0,0,-math.radians(tr/24*135*1.6*(spring(t,1.5) if t>0 else 0)))
        on(turn)
        # pan, mute and solo
        obj(slab(1.8,.3,.06,.15,.02),(clay('#150b13'),),(x,4.62,zz)); obj(slab(.13,.36,.14,.06,.03),(clay('#fff0ee'),),(x+s['pan']*.8,4.62,zz))
        for q,(t_,dx) in enumerate((('M',-.5),('S',.5))): p=label('dk'+t_,t_,.84,.62,'#6a4558','#fff0ee',.40,align='center',heavy=True); obj(slab(.84,.62,.18,.26,.07),(clay('#6a4558'),picture(p,.4,.4)),(x+dx,3.72,zz))
        # the meter
        mx=x-.42; obj(slab(.46,L+.2,.05,.2,.02),(clay('#0f060d'),),(mx,(lane_top+lane_bot)/2,zz)); segs=[(-100,-12,'#6fd0c7',3.4),(-12,-3,'#ffc857',3.0),(-3,10,'#ff4a2e',3.6)]; bars=[]
        for a,b,col,pw in segs: o=obj(slab(.34,1,.10,.02,.01),(glow(col,pw),),(mx,0,zz+.03)); bars.append((o,a,b))
        cap_=obj(slab(.40,.07,.12,.02,.01),(glow('#fff0ee',3),),(mx,0,zz+.03))
        def level(f,i=i,t0=t0,tr=s['trim'],bars=bars,cap_=cap_,mx=mx,hits=nm in ('Kick In','Kick Out','Snare Top','Hi-Hat','Shaker 2','Kalimba')):
            g=tr*glide(part(f,t0,14)); a=env.at(i,SEC+f/24)+g; pk=env.at(i,SEC+f/24,'pk')+g; v=pk if hits else a+0
            for o,lo,hi in bars:
                if v<=lo+.3: o.scale=(1,.001,1); o.hide_render=True; continue
                y0,y1=yy(lo),yy(min(v,hi)); o.hide_render=False; o.scale=(1,max(.001,y1-y0),1); o.location=(mx,(y0+y1)/2,zz+.03)
            cap_.location=(mx,yy(max(v,-70))+.05,zz+.03)
        on(level)
        # the arrow that says where it should be
        tri=bpy.data.meshes.new('tri'); tri.from_pydata([(0,0,.08),(.3,.17,.08),(.3,-.17,.08),(0,0,0),(.3,.17,0),(.3,-.17,0)],[],[(0,2,1),(0,1,4,3),(1,2,5,4),(2,0,3,5)]); ar=obj(tri,(glow('#fff0ee',2.2),),(mx+.27,yy(s['target']),zz+.02))
        def flash(f,ar=ar,t0=t0): ar.scale=(1+.7*math.sin(math.pi*part(f,t0+11,9)),)*3
        on(flash)
        # fader
        fx=x+.52; obj(slab(.16,L+.2,.05,.08,.02),(clay('#0f060d'),),(fx,(lane_top+lane_bot)/2,zz)); fc=fader_cap(.98,.62,.46,CREAM,INK); fc.location=(fx,yy(0),zz+.05)
        # name
        p=label('dn'+str(k),nm,W-.36,1.15,c,ink,.40,align='center',heavy=True); obj(slab(W-.36,1.15,.30,.34,.11),(clay(c),picture(p,.42,.4)),(x,-6.15,zz))
    # the button
    p=label('setlevels','Set levels',7.4,2.1,CORAL,'#5c1a0b',.98,align='center',heavy=True); bt=obj(slab(7.4,2.1,.85,1.04,.36),(clay(CORAL),picture(p,.42,.5)),(-12.0,-9.8,.12))
    @on
    def pushed(f): d=math.sin(math.pi*part(f,press-3,8)); bt.scale=(1+.03*d,1+.03*d,1-.55*d)
    base,ls=letters('Levelled.',3.0,clay('#fff0ea'),(-4.6,-11.4,.12),(0,0,0),depth=.6,bevel=.12); pop_letters(ls,22,1.8)
    obj(coil(12,.5,.32,.1),(gloss('#4f7cff',.15),),(20.5,-7.2,.14),(0,0,65)); obj(pick(1.8),(gloss('#6fd0c7',.1),),(18.4,-11.6,.16),(0,0,20)); obj(foam(8,8,5,.4,.8),(paper('#1b1220',rough=.9),),(-23.5,1.5,.12),(0,0,9)); obj(torus(.95,.27),(gloss('#ffc857',.15),),(-18.2,-7.2,.18)); obj(torus(.95,.27),(gloss('#e7a2e2',.15),),(-19.4,-8.8,.18)); tube_roll(12,.8,gloss('#4f3aa8',.25),loc=(8,12.2,.1),rot=(0,0,9)); obj(stick(13,.26),(gloss('#d8a26a',.3),),(-10,10.8,.4),(0,90,-12))
    Sheet(10,6,gloss('#c06ab8',.25,.7),lambda x,y,f:curl(x,y,f,10,.8,.55,1.0,0,1),loc=(-20.5,11,.2),rot=(0,0,172),thick=.05,back=gloss('#7a3a86',.25)); Sheet(9,5,gloss('#2b8f88',.25,.7),lambda x,y,f:waves(x,y,f,.25,1.3,.10),loc=(22.5,2.5,.2),rot=(0,0,80),thick=.05)
    cu=cursor(1.9); fly(cu,[(-8,(-3,-14,3.6)),(press-3,(-9.9,-9.9,1.75)),(press+6,(-9.9,-9.9,1.75)),(34,(-1,-2.6,3.6)),(56,(8,1.4,3.4)),(76,(12,-2,3.4))],press=[press+1])
    @on
    def cam(f):
        g=keys(f,[(0,0.),(10,.06),(44,1.),(72,1.12)]); look((mix(-9.8,-.2,g),mix(-7.0,-2.9,g),.4),mix(-32,7,g),mix(38,56,g),mix(34,82,g),focus=(mix(-10.5,.5,g),mix(-8.6,-1.5,g),.8))
        st.cam.data.dof.aperture_fstop=mix(.8,2.2,clamp(g))
