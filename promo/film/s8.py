from kit import *
"""The logo: three clips fall into place on the glass."""
def build():
    st=begin(False); st.scene.view_settings.exposure=.42; studio((0,0,0),1.0); camera(110)
    # the colours of the tile, straight from the app's icon
    obj(slab(300,300,.4,.1,.05,2,2),(paper('#ffa28c',grain=.03),),(0,0,-.4)); 
    U=8.4/472; ox=-9.2; oy=.55; big=Image.open(APP+'icon/tile.png').convert('RGBA'); bg=Image.new('RGBA',big.size,(255,235,225,255)); bg.alpha_composite(big); n=big.size[0]/512
    im=bg.crop([int(v*n) for v in (20,20,492,492)]).resize((900,900),Image.LANCZOS).convert('RGB'); im.save(TEX+'tile.png')
    # a squircle, as the icon has
    a=np.linspace(0,2*np.pi,160,endpoint=False); e=2/4.6; q=np.column_stack([np.sign(np.cos(a))*np.abs(np.cos(a))**e,np.sign(np.sin(a))*np.abs(np.sin(a))**e])*236*U; L=[]
    T=.62; B=.2; prof=[(B,0)]+[(B-B*math.sin(t),B-B*math.cos(t)) for t in np.linspace(0,math.pi/2,6)]+[(B-B*math.cos(t),T-B+B*math.sin(t)) for t in np.linspace(0,math.pi/2,6)]+[(B*1.15,T)]
    for ins,z in prof: L.append(np.column_stack([q*(1-ins/(236*U)),np.full(160,z)]))
    v=np.concatenate(L); K=len(L); f_=[(k*160+i,k*160+(i+1)%160,(k+1)*160+(i+1)%160,(k+1)*160+i) for k in range(K-1) for i in range(160)]+[tuple(range((K-1)*160,K*160)),tuple(reversed(range(160)))]; me=bpy.data.meshes.new('sq'); me.from_pydata(v.tolist(),[],f_); me.polygons.foreach_set('use_smooth',[True]*(len(f_)-2)+[False]*2); mi=[0]*len(f_); mi[-2]=1
    for k in range(K-2,K-1):
        for i in range(160): mi[k*160+i]=1
    me.polygons.foreach_set('material_index',mi); uv=me.uv_layers.new(name='UVMap'); idx=np.zeros(len(me.loops),int); me.loops.foreach_get('vertex_index',idx); uv.data.foreach_set('uv',(v[idx][:,:2]/(472*U)+.5).astype('f4').ravel()); me.update()
    tile=obj(me,(clay('#fff6f1'),picture(TEX+'tile.png',.35,.6)),(ox,oy,0))
    @on
    def tl(f): t=part(f,-5,13); s=max(.001,spring(t,1.5)) if t>0 else .001; tile.scale=(s,s,s); tile.rotation_euler=(0,0,math.radians(-26*(1-outc(t))))
    for k,(x,y,w,c) in enumerate(((84,112,344,CORAL),(84,216,250,SUN),(84,320,300,MINT))):
        cx,cy=ox+(x+w/2-256)*U,oy-(y+42-256)*U; o=obj(slab(w*U,84*U,.72,42*U-.001,.30,seg=16,bseg=8),(clay(c,.36,.5),),(cx,cy,T))
        def fall(f,o=o,k=k,cx=cx,cy=cy):
            t0=4.5*k; t=part(f,t0,9); u=1-t; b=ring(f,t0+9,.11,.24); o.location=(cx+u*u*(3 if k%2 else -3),cy+u*1.5,T+.01+13*u*u); o.rotation_euler=(math.radians(30*u),math.radians(-22*u),math.radians((40 if k%2 else -40)*u)); o.scale=(1+.035*b*(t>=1),1+.05*b*(t>=1),1-.22*b*(t>=1)); o.hide_render=t<=0
        on(fall)
    base,ls=letters('MixPrep',4.6,clay('#fff8f4',.4),(-3.6,-.55,0),depth=.5,bevel=.13)
    for i,o in enumerate(ls):
        def go(f,o=o,i=i): t=part(f,18+i*2.0,12); s=max(.001,spring(t,1.9)) if t>0 else .001; o.scale=(s,)*3; o.location=(o['x'],o['y']-1.4*(1-outc(t)),2.2*(1-outc(t)))
        on(go)
    b2,l2=letters('From messy stems to ready to mix.',1.02,clay('#7a2411',.5,.1),(-3.45,-2.75,0),depth=.05,bevel=.012,heavy=True)
    for i,o in enumerate(l2):
        def go(f,o=o,i=i): t=part(f,34+i*.45,10); s=max(.001,outc(t)); o.scale=(s,)*3; o.location=(o['x'],o['y']-.5*(1-outc(t)),0)
        on(go)
    @on
    def cam(f): d=outc(part(f,0,64),3); look((mix(-6.5,0,d),0,0),mix(-16,0,d),mix(58,90,d),mix(78,108,d))
