from kit import *
U=40.
def X(px): return px/U-18
def Y(py): return 11.8-py/U
ROWY=lambda i: Y(120+40*i)
GROUPS=['Drums','Percussion','Bass','Guitars','Keys','Synths','Vocals','FX']
def desk_light(cx=0,cy=0,a=CREAM,b='#ffe9df'):
    obj(slab(220,220,.4,.1,.05,2,2),(paper('#fbeee8'),),(cx,cy,-.4))
def row_parts(i,s,parent=None,lab=True):
    """The label and the clip of one stem, at the places they have in the app."""
    e=empty(parent=parent); num=f"{s['number']:02d}"; name=s['name']
    def two(d,im,px): f=F(int(.40*px)); d.text((.36*px,im.height/2-f.getbbox('x')[3]+(f.getbbox('x')[3]-f.getbbox('x')[1])/2),num,font=f,fill='#8a6a72')
    p=label(f"row{num}",name,9.2,.86,'#fff7f3',INK,.42,x=1.12,extra=two)
    a=obj(slab(9.2,.86,.16,.40,.05),(clay('#fff3ee'),picture(p,.5,.2,own='row'),clay('#fff3ee')),(X(319),0,0),parent=e)
    for k,(t,x) in enumerate((('M',463),('S',493))):
        q=label('btn'+t,t,.62,.62,'#fff7f3',INK,.38,align='center',heavy=True); obj(slab(.62,.62,.2,.31,.08),(clay('#fff3ee'),picture(q,.45,.3)),(X(x),0,0),parent=e)
    c,h=clip_pictures(f"clip{num}",s['overview'],12.8,.76,'#'+s['clay'],'#'+s['ink'],px=150)
    b=obj(slab(12.8,.76,.34,.38,.14),(clay('#'+s['clay']),picture(c,.42,.35,bump=h),clay('#'+s['clay'])),(X(771.5),0,0),parent=e)
    return e
def build(dur=72):
    st=begin(False); desk_light(); studio((0,0,0),1.35)
    camera(95,fstop=2.2)
    # the desk
    obj(slab(30,44,.10,.6,.03),(paper('#ffa993','#ff8f78',angle=60),),(-30,6,0),(0,0,8)); obj(slab(40,20,.10,.6,.03),(paper('#c9efe9','#9fe0d8',angle=20),),(6,-22,.02),(0,0,-5)); obj(slab(26,40,.10,.6,.03),(paper('#ffe3a6','#ffd37a',angle=100),),(32,8,.04),(0,0,-7)); obj(slab(30,16,.1,.6,.03),(paper('#f4d3f1','#e9b6e5'),),(2,21,.06),(0,0,4))
    # the window
    im=Image.open(SHOTS+'list_empty_light.png').convert('RGB'); im.save(TEX+'win.png')
    win=empty((0,0,.1)); obj(slab(36,23.6,.35,.7,.12),(clay('#fbdccd'),picture(TEX+'win.png',.4,.5)),parent=win)
    def panel(n,x0,y0,x1,y1,z=.35,t=.28):
        p=crop('list_empty_light',(x0,y0,x1,y1),n); return obj(slab((x1-x0)/U,(y1-y0)/U,t,.70,.10),(clay('#fff1ea'),picture(p,.35,.7)),(X((x0+x1)/2),Y((y0+y1)/2),z),parent=win)
    panel('pl',24,88,1054,924); panel('pr1',1072,88,1416,562); panel('pr2',1072,578,1416,924)
    z=.35+.28
    ss=[s for s in stems()]; order=sorted(range(20),key=lambda i: ss[i]['raw'].lower()); start={i:k for k,i in enumerate(order)}
    rng=np.random.default_rng(3); rows=[]
    for i,s in enumerate(ss):
        e=row_parts(i,s,win); rows.append((i,e,start[i],rng.uniform(-1,1),rng.uniform(-1,1)))
    @on
    def move(f):
        for i,e,k,a,b in rows:
            t0=8+ (i%7)*3.2 + (i//7)*1.4; t=part(f,t0,20); g=spring(t,.7) if t<1 else 1; up=math.sin(math.pi*clamp(t*1.02))
            e.location=(mix(a*1.6-.3,0,glide(t)),mix(ROWY(k),ROWY(i),g),z+.02+up*(.7+.42*(i%7))+(1-glide(t))*.12*(k%2)); e.rotation_euler=(math.radians(up*-14*(1 if i>k else -1)),0,math.radians(b*3.2*(1-glide(t))+up*2.2*a))
    n=0
    for g in GROUPS:
        m=[i for i,s in enumerate(ss) if s['group']==g]; y0,y1=ROWY(m[0])+.32+.06,ROWY(m[-1])-.32-.06; h=y0-y1; s=ss[m[0]]
        p=label('grp'+g.replace(' ',''),g,2.28,h,'#'+s['clay'],'#'+s['ink'],.40,align='center',heavy=True); o=obj(slab(2.28,h,.42,.36,.15),(clay('#'+s['clay']),picture(p,.42,.35)),(X(84),(y0+y1)/2,z),parent=win)
        def drop(f,o=o,t0=34+n*2.0,y=(y0+y1)/2): t=part(f,t0,10); o.location=(X(84),y,z+9*(1-outc(t,2)) if t<1 else z); s_=max(.001,min(1,t*4)); o.scale=(s_,s_,s_*(1-.18*ring(f,t0+8,.12,.3)))
        on(drop); n+=1
    base,ls=letters('Grouped.',2.75,clay('#fff6f1'),(-31.0,3.4,.12),depth=.5,bevel=.1); pop_letters(ls,41,1.3)
    # props
    obj(foam(7,7,5,.4,.7),(paper('#8a7f8c',rough=.9),),(-27,-7.5,.1),(0,0,14)); obj(pick(1.9),(clay(MINT),),(-20.6,-3.4,.1),(0,0,30)); obj(pick(1.9),(clay(SUN),),(-21.8,-1.2,.1),(0,0,-20)); obj(coil(10,.5,.3,.09),(clay('#8d4f86'),),(-25,11,.1),(0,0,25)); k=knob(.9,.8); k.location=(-20.4,9.2,.1); obj(torus(1.0,.28),(clay(SKY),),(-29,-1.2,.1)); obj(stick(12,.24),(paper('#f0c79a',rough=.5),),(-31,-12.4,.35),(0,90,12))
    cu=cursor(1.5); fly(cu,[(0,(2,-6,2.2)),(10,(-3,-1,2.0)),(24,(1,4,2.2)),(40,(-6,6,2.4)),(56,(-9,-4,2.4)),(72,(-7.5,-4.5,2.4))])
    @on
    def cam(f):
        g=keys(f,[(0,0.),(26,.12),(54,1.),(72,1.)]); d=f/72
        look((mix(-7.5,-11.0,g),mix(1.0,.2,g),mix(.6,.3,g)),mix(-34,0,g)+d*2*(1-g),mix(36,90,g),mix(34,115,g)-d*1.5,roll=0,focus=(mix(-3,-8,g),mix(0,0,g),.8))
        st.cam.data.dof.aperture_fstop=mix(.9,6,g)
