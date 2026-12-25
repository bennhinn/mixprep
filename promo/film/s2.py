from kit import *
"""Named. Every row turns over, from the file's name to its real one."""
def build():
    st=begin(False); studio((0,0,0),1.0); camera(90,fstop=1.3)
    obj(slab(200,200,.4,.1,.05,2,2),(paper('#e9eefb'),),(0,0,-.4))
    obj(slab(24,30,.10,.5,.03),(paper('#c3c8f7','#aeb4f2',angle=80),),(-16,3,0),(0,0,7)); obj(slab(24,18,.10,.5,.03),(paper('#ffd9cc','#ffb7a3',angle=20),),(17,-9,.02),(0,0,-8)); obj(slab(20,14,.1,.5,.03),(paper('#cdeee9','#a4e0d9'),),(16,14,.05),(0,0,11))
    obj(slab(17.4,15.2,.42,.8,.13),(clay('#fff0ea'),),(1.6,0,.1))
    want=['KIK_in_03','SnareTop 120bpm','hihat_FINAL','EGTR Dbl','Rhodes_02','SynthStack v2','LeadVox_01','BV L']; by={s['raw'].split(' - ')[1][:-4]:s for s in stems()}
    pitch=1.78; W,H,T=16.2,1.5,.36
    for k,n in enumerate(want):
        s=by[n]; y=(3.5-k)*pitch; c,i='#'+s['clay'],'#'+s['ink']
        def ex(d,im,px,s=s): wave(d,s['overview'],int(8.6*px),int(.3*px),int(15.6*px),int(1.2*px),'#cdbfc2',cols=330)
        top=label('nr'+str(k),n+'.wav',W,H,'#fffaf7','#7a656d',.62,x=.62,extra=ex)
        nm=s['name'].replace('Electric Guitar Double','Electric Gtr Double') if 0 else s['name']; a,b=clip_pictures('nc'+str(k),s['overview'],W,H,c,i,px=130,text=nm,size=.66 if len(nm)<18 else .58,x0=.62,x1=.6,textw=7.98)
        o=obj(slab(W,H,T,.52,.13,origin='centre'),(clay(c if 0 else '#fff3ee'),picture(top,.5,.2),picture(a,.42,.4,bump=b)),(1.6,y,1)); edge=o.data.materials
        # the side of the slab takes the colour that is up
        side=bpy.data.materials.new('side'+str(k)); side.use_nodes=True; B=side.node_tree.nodes['Principled BSDF']; B.inputs['Roughness'].default_value=.42; B.inputs['Coat Weight'].default_value=.3; o.data.materials[0]=side
        t0=k*9-3
        def flip(f,o=o,y=y,t0=t0,B=B,c=c,k=k):
            t=part(f,t0,12); g=spring(t,1.15) if t>0 else 0; up=math.sin(math.pi*clamp(t*1.15)); near=0
            for q in range(8): near+=math.exp(-((f-(q*9+3))/3.5)**2)*math.exp(-abs(q-k)*1.1)*(q!=k)
            o.rotation_euler=(math.radians(180*g)+.0,math.radians(1.5*up),0); o.location=(1.6-.5*up,y,.52+T/2+.03+1.15*up+.10*near); B.inputs['Base Color'].default_value=(*[mix(p,q,clamp((g-.35)*3)) for p,q in zip(lin('#fff3ee'),lin(c))],1)
        on(flip)
    base,ls=letters('Named.',3.1,clay(CORAL),(-19.7,-1.9,.16),(0,0,0),depth=.6,bevel=.12); pop_letters(ls,6,1.8)
    Sheet(10,6.5,paper('#ffe3a6','#ffc857'),lambda x,y,f:curl(x,y,f,10,.8,.56,1.0,0,1),loc=(-17,9.2,.12),rot=(0,0,160),thick=.05); Sheet(7,5,paper('#f3cdf0','#e7a2e2'),lambda x,y,f:waves(x,y,f,.22,1.5,.10),loc=(15.8,-3.8,.14),rot=(0,0,-12),thick=.05)
    obj(pick(1.8),(clay(MINT),),(-13.4,-6.0,.12),(0,0,-15)); obj(pick(1.8),(clay('#fff3ee'),),(-15.2,-7.0,.12),(0,0,25)); q=knob(1.05,.9,CORAL); q.location=(13.6,4.8,.1); q=knob(.8,.7,SUN); q.location=(15.8,6.2,.1); obj(coil(11,.5,.32,.1),(clay('#8f8cff'),),(-10.5,12.6,.14),(0,0,-20)); obj(torus(.85,.24),(clay(APRICOT),),(12.8,-10.4,.12)); obj(foam(6,6,4,.4,.7),(paper('#77809c',rough=.9),),(-19.5,-9.2,.1),(0,0,18)); tube_roll(9,.7,paper('#ff9f88'),loc=(13.5,11.6,.1),rot=(0,0,32))
    cu=cursor(1.55); path=[(-6,(10.5,9.5,2.6))]+[(k*9+2,(8.6-.25*k+(.9 if k%2 else 0),(3.5-k)*pitch+.2,2.35)) for k in range(8)]+[(80,(9.5,-9,3))]; fly(cu,path,press=[k*9+1 for k in range(8)],lean=.7)
    @on
    def cam(f): d=glide(f/72)*.6+f/72*.4; look((mix(-4.8,-4.2,d),mix(1.6,-1.1,d),.4),mix(-31,-20,d),mix(44,52,d),mix(74,79,d),focus=(0,mix(4.5,-3.5,d),1))
