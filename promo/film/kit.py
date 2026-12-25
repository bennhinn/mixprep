"""Shapes, materials and movement for the MixPrep film. Everything is a function of the frame, so any
frame can be rendered on its own, and motion blur sees the moments in between."""
import bpy, math, json, os
import numpy as np
from mathutils import Vector, Matrix, Euler, Quaternion
from PIL import Image, ImageDraw, ImageFont, ImageFilter
HERE=os.path.dirname(os.path.abspath(__file__)); SHOTS=HERE+'/../capture/shots/'; TEX=HERE+'/tex/'; os.makedirs(TEX,exist_ok=True)
APP=HERE+'/../../app/'; FONTS=APP+'fonts/'; BLACK=FONTS+'Nunito-Black.ttf'; BOLD=FONTS+'Nunito-Bold.ttf'
FPS=24

# ---------------------------------------------------------------- time
def clamp(x,a=0.,b=1.): return max(a,min(b,x))
def part(f,start,length): return clamp((f-start)/length)
def glide(t): return t*t*t*(t*(6*t-15)+10)
def outc(t,p=3): return 1-(1-t)**p
def inc(t,p=3): return t**p
def mix(a,b,t): return a+(b-a)*t
def spring(t,over=1.4):
    u=t-1; return 1+(over+1)*u*u*u+over*u*u
def ring(f,start,freq=.16,decay=.13):
    """A wobble that starts at 1 and dies out."""
    t=f-start; return 0. if t<0 else math.exp(-t*decay)*math.cos(2*math.pi*freq*t)
def keys(f,ks,ease=glide):
    """ks: [(frame, value or tuple)], eased between them."""
    if f<=ks[0][0]: return ks[0][1]
    for (a,x),(b,y) in zip(ks,ks[1:]):
        if f<=b:
            t=ease((f-a)/(b-a)); return mix(x,y,t) if not isinstance(x,(tuple,list)) else tuple(mix(p,q,t) for p,q in zip(x,y))
    return ks[-1][1]

# ---------------------------------------------------------------- colour
def lin(c):
    if isinstance(c,str): c=[int(c.lstrip('#')[i:i+2],16)/255 for i in (0,2,4)]
    return tuple(x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c[:3])
def rgba(c,a=1.): return (*lin(c),a)
def blend(a,b,t):
    a,b=[[int(c.lstrip('#')[i:i+2],16) for i in (0,2,4)] for c in (a,b)]; return '#%02x%02x%02x'%tuple(round(mix(x,y,t)) for x,y in zip(a,b))
CORAL,SUN,MINT,LILAC,SKY,PERI,PEACH,CREAM,INK='#ff8f73','#ffc857','#6fd0c7','#e7a2e2','#82c4ee','#aeb4f2','#f9d5c4','#fff3ee','#3a2630'
APRICOT,LEAF,ROSE='#f9ae6e','#a9d374','#f29db0'
PLUM,PLUM2,PLUM3,PLUM4='#2b1c27','#3a2434','#4a3040','#6a4558'

# ---------------------------------------------------------------- scene
class Stage: pass
def begin(dark=False,seed=0):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s=Stage(); s.dark=dark; s.fns=[]; s.scene=bpy.context.scene; s.mats={}; sc=s.scene; sc.render.fps=FPS; sc.frame_start=0; sc.frame_end=2000
    global ST; ST=s
    sc.view_settings.view_transform='Khronos PBR Neutral' ; sc.view_settings.exposure=(.12 if dark else .42)
    w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; nt=w.node_tree; bg=nt.nodes['Background']
    # A soft studio: bright above, a little colour from the sides.
    tc=nt.nodes.new('ShaderNodeTexCoord'); sep=nt.nodes.new('ShaderNodeSeparateXYZ'); ramp=nt.nodes.new('ShaderNodeValToRGB'); mp=nt.nodes.new('ShaderNodeMapRange')
    nt.links.new(tc.outputs['Generated'],sep.inputs[0]); nt.links.new(sep.outputs['Z'],mp.inputs[0]); mp.inputs[1].default_value=-.2; mp.inputs[2].default_value=1
    nt.links.new(mp.outputs[0],ramp.inputs[0]); nt.links.new(ramp.outputs[0],bg.inputs[0]); e=ramp.color_ramp.elements
    if dark: e[0].color=rgba('#4a2c55'); e[1].color=rgba('#a9a2d8'); bg.inputs[1].default_value=.42
    else: e[0].color=rgba('#ffd9cc'); e[1].color=rgba('#f3f4ff'); bg.inputs[1].default_value=.62
    s.world=bg
    return s
def on(fn): ST.fns.append(fn); return fn
def link(o): ST.scene.collection.objects.link(o); return o
def light(loc,to,size,power,color='#ffffff',shape='RECTANGLE',size_y=None):
    l=bpy.data.lights.new('l','AREA'); l.shape=shape; l.size=size; l.size_y=size_y or size; l.energy=power; l.color=lin(color); o=link(bpy.data.objects.new('l',l)); o.location=loc
    o.rotation_euler=(Vector(to)-Vector(loc)).to_track_quat('-Z','Y').to_euler(); return o
def studio(center=(0,0,0),k=1.0):
    c=Vector(center); at=lambda x,y,z: tuple(c+Vector((x,y,z)))
    if ST.dark:
        light(at(-14,16,20),c,9,7800*k,'#fff1ea'); light(at(20,8,9),c,5,1250*k,'#8fd8ff',size_y=14); light(at(-18,-12,7),c,4,750*k,'#ff9cc0',size_y=12)
    else:
        light(at(-26,20,22),c,10,7600*k,'#fff1e4'); light(at(22,-10,20),c,16,1200*k,'#dfe6ff')
def camera(lens=85,fstop=None):
    c=bpy.data.cameras.new('c'); c.lens=lens; c.sensor_width=36; c.clip_end=2000; o=link(bpy.data.objects.new('c',c)); ST.scene.camera=o; o.rotation_mode='QUATERNION'
    if fstop: c.dof.use_dof=True; c.dof.aperture_fstop=fstop
    ST.cam=o; return o
def look(target,az,el,dist,roll=0,focus=None):
    """Looks at the target from a direction: az turns around it, el=90 is straight down."""
    a,e=math.radians(az),math.radians(el); d=Vector((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e)))
    o=ST.cam; t=Vector(target); o.location=t+d*dist
    f=-d; right=Vector((math.cos(a),math.sin(a),0)); up=right.cross(f); m=Matrix((right,up,-f)).transposed(); o.rotation_quaternion=(m.to_quaternion() @ Quaternion((0,0,1),math.radians(roll)))
    if o.data.dof.use_dof: o.data.dof.focus_distance=(Vector(focus)-o.location).dot(f) if focus else dist

# ---------------------------------------------------------------- materials
def _mat(key,make):
    if key in ST.mats: return ST.mats[key]
    m=bpy.data.materials.new(str(key)[:60]); m.use_nodes=True; ST.mats[key]=m; make(m,m.node_tree,m.node_tree.nodes['Principled BSDF']); return m
def _img(nt,path,alpha=False):
    t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(path,check_existing=True); t.interpolation='Cubic'; t.extension='EXTEND'; return t
def _grain(nt,b,scale,strength,dist=.02):
    n=nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value=scale; n.inputs['Detail'].default_value=3; tc=nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tc.outputs['Object'],n.inputs['Vector'])
    bu=nt.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value=strength; bu.inputs['Distance'].default_value=dist; nt.links.new(n.outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal']); return bu
def clay(c,rough=.42,coat=.35):
    def make(m,nt,b):
        b.inputs['Base Color'].default_value=rgba(c); b.inputs['Roughness'].default_value=rough; b.inputs['Coat Weight'].default_value=coat; b.inputs['Coat Roughness'].default_value=.28; b.inputs['Sheen Weight'].default_value=.15; b.inputs['Sheen Tint'].default_value=rgba('#ffffff')
        _grain(nt,b,9,.05)
    return _mat(('clay',c,rough,coat),make)
def paper(c,c2=None,rough=.62,angle=0,grain=.12):
    """Card, with a gradient over its own length when it has two colours."""
    def make(m,nt,b):
        b.inputs['Roughness'].default_value=rough; b.inputs['Sheen Weight'].default_value=.2; b.inputs['Base Color'].default_value=rgba(c); _grain(nt,b,26,grain)
        if c2:
            uv=nt.nodes.new('ShaderNodeUVMap'); mp=nt.nodes.new('ShaderNodeMapping'); mp.inputs['Location'].default_value=(-.5,-.5,0); mp2=nt.nodes.new('ShaderNodeMapping'); mp2.inputs['Rotation'].default_value=(0,0,math.radians(angle)); mp2.inputs['Location'].default_value=(.5,.5,0)
            r=nt.nodes.new('ShaderNodeValToRGB'); sep=nt.nodes.new('ShaderNodeSeparateXYZ'); r.color_ramp.interpolation='EASE'
            nt.links.new(uv.outputs[0],mp.inputs[0]); nt.links.new(mp.outputs[0],mp2.inputs[0]); nt.links.new(mp2.outputs[0],sep.inputs[0]); nt.links.new(sep.outputs['X'],r.inputs[0]); r.color_ramp.elements[0].color=rgba(c); r.color_ramp.elements[1].color=rgba(c2); nt.links.new(r.outputs[0],b.inputs['Base Color'])
    return _mat(('paper',c,c2,rough,angle,grain),make)
def ribbed(c,scale=9,strength=.5,rough=.5,axis='X'):
    """Fine ribs, like cloth or a carbon mat."""
    def make(m,nt,b):
        b.inputs['Base Color'].default_value=rgba(c); b.inputs['Roughness'].default_value=rough; tc=nt.nodes.new('ShaderNodeTexCoord'); w=nt.nodes.new('ShaderNodeTexWave'); w.bands_direction=axis; w.inputs['Scale'].default_value=scale; nt.links.new(tc.outputs['Object'],w.inputs['Vector'])
        bu=nt.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value=strength; bu.inputs['Distance'].default_value=.03; nt.links.new(w.outputs[1],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
    return _mat(('rib',c,scale,strength,axis),make)
def gloss(c,rough=.12,coat=1.):
    def make(m,nt,b): b.inputs['Base Color'].default_value=rgba(c); b.inputs['Roughness'].default_value=rough+.2; b.inputs['Coat Weight'].default_value=coat; b.inputs['Coat Roughness'].default_value=rough
    return _mat(('gloss',c,rough,coat),make)
def glass(c='#ffffff',rough=.05,film=0,ior=1.45):
    def make(m,nt,b):
        b.inputs['Base Color'].default_value=rgba(c); b.inputs['Transmission Weight'].default_value=1; b.inputs['Roughness'].default_value=rough; b.inputs['IOR'].default_value=ior
        if film: b.inputs['Thin Film Thickness'].default_value=film; b.inputs['Thin Film IOR'].default_value=1.6
        # Light goes straight through for shadows, which keeps them soft and free of noise.
        lp=nt.nodes.new('ShaderNodeLightPath'); tr=nt.nodes.new('ShaderNodeBsdfTransparent'); tr.inputs[0].default_value=rgba(blend(c,'#ffffff',.35)); mx=nt.nodes.new('ShaderNodeMixShader'); out=nt.nodes['Material Output']
        nt.links.new(lp.outputs['Is Shadow Ray'],mx.inputs[0]); nt.links.new(b.outputs[0],mx.inputs[1]); nt.links.new(tr.outputs[0],mx.inputs[2]); nt.links.new(mx.outputs[0],out.inputs[0])
    return _mat(('glass',c,rough,film),make)
def film(c,alpha=.55,rough=.25):
    """Tinted see-through sheet: cheaper than glass, and it doesn't bend what is behind it."""
    def make(m,nt,b): b.inputs['Base Color'].default_value=rgba(c); b.inputs['Alpha'].default_value=alpha; b.inputs['Roughness'].default_value=rough; b.inputs['Coat Weight'].default_value=1; b.inputs['Coat Roughness'].default_value=.08
    return _mat(('film',c,alpha,rough),make)
def glow(c,power=4.):
    def make(m,nt,b): b.inputs['Base Color'].default_value=rgba(c); b.inputs['Emission Color'].default_value=rgba(c); b.inputs['Emission Strength'].default_value=power
    return _mat(('glow',c,power),make)
def picture(path,rough=.45,coat=.3,bump=None,emit=0.,bumpiness=.5,own=None):
    """A picture on a surface, pressed in where the bump picture is dark."""
    def make(m,nt,b):
        t=_img(nt,path); nt.links.new(t.outputs[0],b.inputs['Base Color']); b.inputs['Roughness'].default_value=rough; b.inputs['Coat Weight'].default_value=0; b.inputs['Specular IOR Level'].default_value=.10; b.inputs['Roughness'].default_value=.6
        if bump:
            h=_img(nt,bump); h.image.colorspace_settings.name='Non-Color'; bu=nt.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value=bumpiness; bu.inputs['Distance'].default_value=.05; nt.links.new(h.outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
        if emit: nt.links.new(t.outputs[0],b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value=emit
    return _mat(('pic',path,bump,emit,rough,own),make)

# ---------------------------------------------------------------- shapes
def obj(me,mats=(),loc=(0,0,0),rot=(0,0,0),scale=1.,name='o',parent=None):
    o=bpy.data.objects.new(name,me); link(o); o.location=loc; o.rotation_euler=tuple(math.radians(r) for r in rot); o.scale=(scale,)*3 if not isinstance(scale,(tuple,list)) else scale
    if mats and not me.materials:
        for m in mats: me.materials.append(m)
    if parent: o.parent=parent
    return o
def empty(loc=(0,0,0),rot=(0,0,0),parent=None): return obj_e(loc,rot,parent)
def obj_e(loc,rot,parent):
    o=bpy.data.objects.new('e',None); link(o); o.location=loc; o.rotation_euler=tuple(math.radians(r) for r in rot); o.parent=parent; return o
def _outline(w,h,r,seg):
    r=min(r,w/2-1e-4,h/2-1e-4); r=max(r,1e-4); c=[(w/2-r,h/2-r,0),(-w/2+r,h/2-r,90),(-w/2+r,-h/2+r,180),(w/2-r,-h/2+r,270)]; cs=[];ns=[]
    for x,y,a in c:
        for i in range(seg+1): t=math.radians(a+90*i/seg); cs.append((x,y)); ns.append((math.cos(t),math.sin(t)))
    return np.array(cs),np.array(ns),r
def slab(w,h,t,r=.3,bevel=.06,seg=10,bseg=5,origin='bottom'):
    """A rounded plate, centred, with its underside on z=0. Materials: 0 body, 1 top, 2 underside."""
    cs,ns,r=_outline(w,h,r,seg); b=min(bevel,r*.98,t/2); n=len(cs); loops=[]
    for i in range(bseg+1): a=math.pi/2*i/bseg; loops.append((r-b+b*math.sin(a),b-b*math.cos(a)))
    for i in range(bseg+1): a=math.pi/2*i/bseg; loops.append((r-b+b*math.cos(a),t-b+b*math.sin(a)))
    inner=max(1e-4,(r-b)*.96); loops=[(inner,0)]+loops+[(inner,t)]
    v=np.concatenate([np.column_stack([cs+ns*rr,np.full(n,z)]) for rr,z in loops]); L=len(loops); faces=[]; 
    for k in range(L-1):
        for i in range(n): j=(i+1)%n; faces.append((k*n+i,k*n+j,(k+1)*n+j,(k+1)*n+i))
    faces.append(tuple(range((L-1)*n,L*n))); faces.append(tuple(reversed(range(n))))
    if origin=='centre': v[:,2]-=t/2
    me=bpy.data.meshes.new('slab'); me.from_pydata(v.tolist(),[],faces); nf=len(faces)
    mi=np.zeros(nf,int); ring_=n; mi[-2]=1; mi[-1]=2; mi[nf-2-ring_:nf-2]=1; mi[:ring_]=2
    # the top's edge belongs to the top picture as well
    top=(L-1)-1-bseg; 
    for k in range(top,L-1): mi[k*n:(k+1)*n]=1
    for k in range(0,1+bseg): mi[k*n:(k+1)*n]=2
    me.polygons.foreach_set('material_index',mi); sm=np.ones(nf,bool); sm[-2:]=False; me.polygons.foreach_set('use_smooth',sm)
    uv=me.uv_layers.new(name='UVMap'); idx=np.zeros(len(me.loops),int); me.loops.foreach_get('vertex_index',idx); P=v[idx]; st=np.zeros(len(me.polygons),int); tot=np.zeros(len(me.polygons),int); me.polygons.foreach_get('loop_start',st); me.polygons.foreach_get('loop_total',tot); pm=np.repeat(mi,tot)
    U=np.column_stack([P[:,0]/w+.5,np.where(pm==2,.5-P[:,1]/h,.5+P[:,1]/h)]); uv.data.foreach_set('uv',U.astype('f4').ravel()); me.update(); return me
def lathe(profile,seg=48,ridges=0,depth=0.,caps=True):
    """Turns a list of (radius, z) around the z axis."""
    P=np.array(profile,float); a=np.arange(seg)*2*np.pi/seg; k=1-depth*(.5+.5*np.sign(np.sin(a*ridges)))[None,:] if ridges else np.ones((1,seg)); R=P[:,0:1]*k
    v=np.stack([R*np.cos(a),R*np.sin(a),np.repeat(P[:,1:2],seg,1)],-1).reshape(-1,3); faces=[(i*seg+j,i*seg+(j+1)%seg,(i+1)*seg+(j+1)%seg,(i+1)*seg+j) for i in range(len(P)-1) for j in range(seg)]
    if caps: faces+=[tuple(reversed(range(seg))),tuple(range((len(P)-1)*seg,len(P)*seg))]
    me=bpy.data.meshes.new('lathe'); me.from_pydata(v.tolist(),[],faces); me.polygons.foreach_set('use_smooth',[True]*(len(faces)-2)+[not caps]*2); me.update(); return me
def disc(r,t,b=.05,seg=64,ridges=0,depth=0.):
    pr=[(r-b-.002,0)]+[(r-b+b*math.sin(a),b-b*math.cos(a)) for a in np.linspace(0,math.pi/2,5)]+[(r-b+b*math.cos(a),t-b+b*math.sin(a)) for a in np.linspace(0,math.pi/2,5)]+[(r-b-.002,t)]; return lathe(pr,seg if not ridges else ridges*8,ridges,depth)
def torus(R,r,seg=64,rs=20):
    a=np.linspace(0,2*np.pi,rs+1); return lathe([(R+r*math.cos(x),r+r*math.sin(x)) for x in a],seg,caps=False)
def tube(points,r,seg=12,closed=False,caps=True):
    """A round cord along points."""
    P=np.array(points,float); n=len(P); T=np.gradient(P,axis=0); T/=np.linalg.norm(T,axis=1,keepdims=True)+1e-9; up=np.array([0,0,1.]); 
    N=np.cross(T,up); bad=np.linalg.norm(N,axis=1)<1e-3; N[bad]=[1,0,0]; N/=np.linalg.norm(N,axis=1,keepdims=True); B=np.cross(T,N); a=np.arange(seg)*2*np.pi/seg
    v=(P[:,None]+r*(N[:,None]*np.cos(a)[None,:,None]+B[:,None]*np.sin(a)[None,:,None])).reshape(-1,3); f=[(i*seg+j,(i+1)*seg+j,(i+1)*seg+(j+1)%seg,i*seg+(j+1)%seg) for i in range(n-1) for j in range(seg)]
    if caps: f+=[tuple(range(seg)),tuple(reversed(range((n-1)*seg,n*seg)))]
    me=bpy.data.meshes.new('tube'); me.from_pydata(v.tolist(),[],f); me.polygons.foreach_set('use_smooth',[True]*len(f)); me.update(); return me

class Sheet:
    """Paper that can bend. bend(x,y,frame) gives the place of every point; x and y start in the middle."""
    def __init__(s,w,h,mat,bend=None,nx=90,ny=24,thick=.035,r=.25,back=None,loc=(0,0,0),rot=(0,0,0),parent=None,still=False):
        u=np.linspace(-1,1,nx); vv=np.linspace(-1,1,ny); V=np.repeat(vv,nx); U=np.tile(u,ny)
        # round corners: rows near the ends are shorter
        rows=np.concatenate([np.linspace(0,1,5)[:-1]**2*r*2/h-1,np.linspace(-1+2*r/h,1-2*r/h,max(2,ny-8)),1-np.linspace(1,0,5)[1:]**2*r*2/h]) if r>0 else vv; ny=len(rows); V=np.repeat(rows,nx); U=np.tile(u,ny)
        d=np.clip((np.abs(V)*h/2-(h/2-r))/max(r,1e-6),0,1); inset=r*(1-np.sqrt(np.maximum(0,1-d*d))); s.x=U*(w/2-inset); s.y=V*h/2; n=len(U)
        f=[(j*nx+i,j*nx+i+1,(j+1)*nx+i+1,(j+1)*nx+i) for j in range(ny-1) for i in range(nx-1)]; me=bpy.data.meshes.new('sheet'); me.from_pydata(np.column_stack([s.x,s.y,np.zeros(n)]).tolist(),[],f); me.polygons.foreach_set('use_smooth',[True]*len(f))
        idx=np.zeros(len(me.loops),int); me.loops.foreach_get('vertex_index',idx); uv=me.uv_layers.new(name='UVMap'); uv.data.foreach_set('uv',np.column_stack([s.x/w+.5,s.y/h+.5])[idx].astype('f4').ravel())
        me.materials.append(mat); s.o=obj(me,(),loc,rot,parent=parent); s.me=me; s.w,s.h=w,h
        so=s.o.modifiers.new('s','SOLIDIFY'); so.thickness=thick; so.offset=1; so.use_even_offset=False
        if back: me.materials.append(back); so.material_offset=1; so.material_offset_rim=1; so.offset=-1; so.use_flip_normals=False
        s.bend=bend
        if bend:
            if still: s.update(0)
            else: on(s.update)
    def update(s,f):
        v=np.column_stack(s.bend(s.x,s.y,f)).astype('f4'); s.me.vertices.foreach_set('co',v.ravel()); s.me.update()
def rolled(x,edge,r,up=True):
    """Flat until the edge, then rolled up from there. Gives x and z."""
    s=np.maximum(0,x-edge); th=s/r; k=np.maximum(.45,1-.022*th); return np.where(x<edge,x,edge+r*k*np.sin(th)),np.where(x<edge,0,r-r*k*np.cos(th))
def rolled_back(x,edge,r):
    a,z=rolled(-x,-edge,r); return -a,z

# ---------------------------------------------------------------- letters
_font={}
_glyph={}
def glyph(ch,p,size,depth,bevel):
    """A letter as soft clay: its outline as distances, so every edge can be round without folding over itself."""
    from scipy.ndimage import distance_transform_edt as edt; from skimage.measure import marching_cubes
    key=(ch,p,size,depth,bevel)
    if key in _glyph and _glyph[key][0] is ST: return _glyph[key][1]
    R=118; Q=4; fo=ImageFont.truetype(p,R*Q); w=int(fo.getlength(ch))+R*Q//2; h=int(R*Q*1.5); im=Image.new('L',(w,h),0); base=int(R*Q*1.08); ImageDraw.Draw(im).text((R*Q//4,base),ch,font=fo,fill=255,anchor='ls')
    m=np.asarray(im)>127; d=(edt(~m)-edt(m))/(R*Q)*size; d=d[:h//Q*Q,:w//Q*Q].reshape(h//Q,Q,w//Q,Q).mean((1,3)); px=size/R; H=depth+2*bevel; r=min(bevel*2.0,H*.45); nz=max(14,int(H/px*1.0)+6); z=(np.arange(nz)-3)*(H/(nz-7)); 
    A=(d+r)[...,None]; B=(np.abs(z-H/2)-H/2+r)[None,None,:]; f=np.minimum(np.maximum(A,B),0)+np.sqrt(np.maximum(A,0)**2+np.maximum(B,0)**2)-r
    v,t,n,_=marching_cubes(f.astype('f4'),0,spacing=(1,1,1)); V=np.column_stack([(v[:,1]*Q+Q/2-R*Q/4)/(R*Q)*size,(base-(v[:,0]*Q+Q/2))/(R*Q)*size,np.interp(v[:,2],np.arange(nz),z)])
    me=bpy.data.meshes.new('g'); me.from_pydata(V.tolist(),[],t.tolist()); me.polygons.foreach_set('use_smooth',[True]*len(t)); me.update(); 
    a_,b_,c_=V[t[0][0]],V[t[0][1]],V[t[0][2]]; e=len(t); T=V[t]; vol=np.einsum('ij,ij->i',T[:,0],np.cross(T[:,1],T[:,2])).sum()
    if vol<0: me.flip_normals()
    _glyph[key]=(ST,me); return me
def letters(text,size,mat,loc=(0,0,0),rot=(0,0,0),depth=.12,bevel=.03,heavy=True,align='left',parent=None,spacing=1.02):
    """One object for each letter, so they can come in one by one. Returns them with their widths."""
    p=BLACK if heavy else BOLD; fo=ImageFont.truetype(p,1000); base=empty(loc,rot,parent); out=[]; total=fo.getlength(text)/1000*size*spacing; off={'left':0,'center':-total/2,'right':-total}[align]
    for i,ch in enumerate(text):
        if ch==' ': continue
        adv=fo.getlength(ch)/1000*size; x0=(fo.getlength(text[:i+1])-fo.getlength(ch))/1000*size*spacing; cx,cy=adv/2,size*.35; me=glyph(ch,p,size,depth,bevel)
        if not me.materials: me.materials.append(mat); me.transform(Matrix.Translation((-cx,-cy,0)))
        o=obj(me,(),(off+x0+cx,cy,0),parent=base); o['x']=off+x0+cx; o['y']=cy; out.append(o)
    base['width']=total; return base,out
def pop_letters(ls,start,step=1.6,length=11,height=.9,leave=None):
    """They drop in with a bounce."""
    @on
    def go(f):
        for i,o in enumerate(ls):
            t=part(f,start+i*step,length); s=max(.001,spring(t,2.0)) if t>0 else .001; o.scale=(s,s,s); o.location=(o['x'],o['y'],height*(1-outc(t))*1.0); o.rotation_euler=(math.radians(-50*(1-spring(t,1.6))),0,math.radians((8 if i%2 else -8)*(1-t)))

# ---------------------------------------------------------------- pictures with words and waveforms
def F(size,heavy=False): return ImageFont.truetype(BLACK if heavy else BOLD,size)
def label(name,text,w,h,bg,fg,size,x=None,heavy=False,align='left',px=150,extra=None):
    """w and h in scene units."""
    W,H=int(w*px),int(h*px); im=Image.new('RGB',(W,H),bg); d=ImageDraw.Draw(im); f=F(int(size*px),heavy); tw=d.textlength(text,font=f)
    if align=='center' and tw>W*.86: f=F(int(size*px*W*.86/tw),heavy); tw=d.textlength(text,font=f)
    X=(x if x is not None else .35)*px if align=='left' else (W-tw)/2 if align=='center' else W-tw-(x or .35)*px
    asc,desc=f.getmetrics(); d.text((X,H/2-f.getbbox('x')[3]+(f.getbbox('x')[3]-f.getbbox('x')[1])/2),text,font=f,fill=fg)
    if extra: extra(d,im,px)
    p=TEX+name+'.png'; im.save(p); return p
def wave(d,ov,x0,y0,x1,y1,fg,cols=None):
    lo=np.array(ov[0::2]); hi=np.array(ov[1::2]); peak=max(.02,np.abs(ov).max()); n=int(cols or min(len(lo),x1-x0)); e=np.linspace(0,len(lo),n+1).astype(int); X=np.linspace(x0,x1,n); m=(y0+y1)/2; a=(y1-y0)/2
    hi=np.array([hi[i:max(i+1,j)].max() for i,j in zip(e,e[1:])]); lo=np.array([lo[i:max(i+1,j)].min() for i,j in zip(e,e[1:])]); up=[(x,min(m-1.5,m-v/peak*a)) for x,v in zip(X,hi)]; dn=[(x,max(m+1.5,m-v/peak*a)) for x,v in zip(X,lo)]; d.polygon(up+dn[::-1],fill=fg)
def clip_pictures(key,ov,w,h,clay_,ink,px=130,text=None,size=.4,x0=.35,x1=None,textw=0):
    """The clip's colours, and the same as a height for pressing the waveform in."""
    W,H=int(w*px),int(h*px); im=Image.new('RGB',(W,H),clay_); hm=Image.new('L',(W,H),255); 
    for q,fg in ((im,ink),(hm,0)):
        d=ImageDraw.Draw(q); wave(d,ov,int((x0+textw)*px),int(H*.12),int(W-(x1 if x1 is not None else x0)*px),int(H*.88),fg)
        if text: f=F(int(size*px),True); d.text((x0*px,H/2-f.getbbox('x')[3]+(f.getbbox('x')[3]-f.getbbox('x')[1])/2),text,font=f,fill=fg)
    hm=hm.filter(ImageFilter.GaussianBlur(1.6)); a,b=TEX+key+'.png',TEX+key+'_h.png'; im.save(a); hm.save(b); return a,b
def crop(shot,box,name,scale=3):
    p=TEX+name+'.png'
    im=Image.open(SHOTS+shot+'.png').convert('RGB').crop([int(v*scale) for v in box]); im.save(p); return p

# ---------------------------------------------------------------- the cursor and props
def arrow_glass():
    def make(m,nt,b):
        b.inputs['Base Color'].default_value=rgba('#8f8cff'); b.inputs['Transmission Weight'].default_value=.45; b.inputs['Roughness'].default_value=.12; b.inputs['Coat Weight'].default_value=1; b.inputs['Coat Roughness'].default_value=.05; b.inputs['Thin Film Thickness'].default_value=460; b.inputs['Thin Film IOR'].default_value=1.7; b.inputs['Emission Color'].default_value=rgba('#7f7bff'); b.inputs['Emission Strength'].default_value=.18
    return _mat('arrow',make)
def cursor(size=1.,mat=None):
    """The folded glass arrow. Its tip is the origin; it points up the y axis."""
    P=np.array([(0,0,0),(-.62,-1.45,-.02),(0,-1.08,.34),(.62,-1.45,-.02)])*size; t=.13*size; lo=P.copy(); hi=P+np.array([0,0,t]); v=np.concatenate([lo,hi]); f=[(0,1,2),(0,2,3),(4,6,5),(4,7,6),(0,5,1),(0,4,5),(1,6,2),(1,5,6),(2,7,3),(2,6,7),(3,4,0),(3,7,4)]
    me=bpy.data.meshes.new('cur'); me.from_pydata(v.tolist(),[],[tuple(reversed(x)) for x in f]); me.update(); o=obj(me,(mat or arrow_glass(),)); b=o.modifiers.new('b','BEVEL'); b.width=.03*size; b.segments=2; o.rotation_mode='XYZ'; return o
def fly(o,path,press=(),lean=1.0,heading=-28,bob=.0):
    """Moves the cursor along its places and leans it into the movement."""
    def at(f): return Vector(keys(f,path))
    @on
    def go(f):
        p=at(f); v=(at(f+1)-at(f-1))/2; sp=min(1.2,v.length); down=sum(math.sin(math.pi*part(f,q-3,7)) for q in press); p=p+Vector((0,0,-.5*down+bob*math.sin(f*.09)))
        o.location=p; h=math.radians(heading); o.rotation_euler=(math.radians(18)-v.y*.5*lean+.0*sp,v.x*.55*lean,h-v.x*.35*lean)
def knob(r=.6,h=.5,c=MINT,mark=INK,ridges=22):
    e=empty(); a=obj(disc(r,h*.55,.05,ridges=ridges,depth=.05),(clay(blend(c,'#000000',.12)),),parent=e); b=obj(disc(r*.84,h,.09),(clay(c),),parent=e); m=obj(slab(.11*r/.6,r*.42,.05,.05,.02),(clay(mark),),(0,r*.48,h-.012),parent=e); return e
def fader_cap(w=1.05,h=.68,t=.46,c=CREAM,mark=INK):
    e=empty(); obj(slab(w,h,t,.2,.13),(clay(c),),parent=e); obj(slab(w*.66,.07,.03,.03,.012),(clay(mark),),(0,0,t-.008),parent=e); return e
def coil(turns=9,r=.42,pitch=.24,cord=.06):
    n=turns*22; a=np.linspace(0,turns*2*np.pi,n); x=a/(2*np.pi)*pitch; return tube(np.column_stack([x-turns*pitch/2,r*np.cos(a),r+cord+r*np.sin(a)]),cord,10)
def pick(size=1.,t=.09):
    """A guitar pick."""
    a=np.linspace(0,2*np.pi,60,endpoint=False); r=1+.16*np.cos(3*(a-np.pi/2))*-1; o=np.column_stack([np.cos(a)*r*.62,np.sin(a)*r*.68])*size; L=[]; b=.035*size
    for k,(s,z) in enumerate([(1-b*1.6,0),(1-b*.4,b*.35),(1,b),(1,t-b),(1-b*.4,t-b*.35),(1-b*1.6,t)]): L.append(np.column_stack([o*s,np.full(60,z)]))
    v=np.concatenate(L); f=[(k*60+i,k*60+(i+1)%60,(k+1)*60+(i+1)%60,(k+1)*60+i) for k in range(5) for i in range(60)]+[tuple(range(300,360)),tuple(reversed(range(60)))]; me=bpy.data.meshes.new('pick'); me.from_pydata(v.tolist(),[],f); me.polygons.foreach_set('use_smooth',[True]*300+[False]*2); me.update(); return me
def foam(w=4,h=4,n=5,t=.35,d=.55):
    """A tile of acoustic foam: rows of wedges, turned per square."""
    nx=n*8+1; g=np.linspace(0,1,nx); X,Y=np.meshgrid(g,g); tri=lambda q:1-np.abs(((q*n*2)%1)*2-1); cell=(np.floor(X*n*.999)+np.floor(Y*n*.999))%2; Z=t+d*np.where(cell>0,tri(X),tri(Y)); v=np.column_stack([(X.ravel()-.5)*w,(Y.ravel()-.5)*h,Z.ravel()]); f=[(j*nx+i,j*nx+i+1,(j+1)*nx+i+1,(j+1)*nx+i) for j in range(nx-1) for i in range(nx-1)]
    me=bpy.data.meshes.new('foam'); me.from_pydata(v.tolist(),[],f); me.update(); return me
def stick(L=9,r=.2):
    return lathe([(.0,0),(.06,.02),(.16,.12),(.19,.3),(.15,.46),(.1,.62),(.12,.9),(r,2.6),(r,L-.12),(r*.9,L-.03),(0,L)],28)
def tube_roll(L,r,mat,inner=None,loc=(0,0,0),rot=(0,0,0)):
    """A rolled up sheet, seen as a spiral at its ends."""
    a=np.linspace(0,2*np.pi*2.6,110); k=r*(1-.13*a/(2*np.pi)); sh=np.column_stack([k*np.cos(a),k*np.sin(a)+r]); n=len(a); v=np.concatenate([np.column_stack([np.full(n,s*L/2),sh]) for s in (-1,1)]); f=[(i,i+1,n+i+1,n+i) for i in range(n-1)]; me=bpy.data.meshes.new('roll'); me.from_pydata(v.tolist(),[],f); me.polygons.foreach_set('use_smooth',[True]*len(f)); me.update(); o=obj(me,(mat,),loc,rot); s=o.modifiers.new('s','SOLIDIFY'); s.thickness=.05*r/.4; return o

# ---------------------------------------------------------------- pictures
def ready(w,h,spp,shutter=.5,bounces=4,threshold=.03):
    sc=ST.scene; r=sc.render; r.engine='CYCLES'; r.resolution_x=w; r.resolution_y=h; r.resolution_percentage=100; r.use_persistent_data=True; r.image_settings.file_format='PNG'; r.image_settings.color_depth='16' if False else '8'; r.image_settings.compression=30
    c=sc.cycles; c.device='CPU'; c.samples=spp; c.use_adaptive_sampling=True; c.adaptive_threshold=threshold; c.adaptive_min_samples=0; c.use_denoising=True; c.denoiser='OPENIMAGEDENOISE'; c.denoising_input_passes='RGB_ALBEDO_NORMAL'; c.denoising_prefilter='FAST'; c.denoising_quality='BALANCED'
    c.max_bounces=bounces; c.diffuse_bounces=2; c.glossy_bounces=2; c.transmission_bounces=4; c.transparent_max_bounces=6; c.caustics_reflective=False; c.caustics_refractive=False; c.sample_clamp_indirect=4; c.sample_clamp_direct=0; c.use_light_tree=False; c.blur_glossy=1; c.use_fast_gi=False
    r.use_motion_blur=shutter>0; r.motion_blur_shutter=max(.01,shutter); r.threads_mode='AUTO'; r.filter_size=1.4 if hasattr(r,'filter_size') else None
    bpy.app.handlers.frame_change_pre.clear(); bpy.app.handlers.frame_change_pre.append(lambda s,d=None:[fn(s.frame_current+s.frame_subframe) for fn in ST.fns])
def render(frame,path): ST.scene.frame_set(frame); ST.scene.render.filepath=path; bpy.ops.render.render(write_still=True)
STEMS=None
def stems():
    global STEMS
    if STEMS is None: STEMS=json.load(open(SHOTS+'mixed.json'))
    return STEMS

class Env:
    def __init__(s): d=np.load(HERE+'/env.npz'); s.avg,s.pk=d['avg'],d['pk']
    def at(s,i,sec,what='avg'):
        a=getattr(s,what)[i]; q=clamp(sec*30,0,len(a)-1.001); k=int(q); return a[k]+(a[k+1]-a[k])*(q-k)
SCALE=[(10,0),(6,.08),(0,.22),(-6,.36),(-12,.48),(-24,.62),(-36,.76),(-48,.86),(-72,.95),(-100,1)]
def place_of(db):
    """MixPrep's own scale for faders and meters: 0 at the top, 1 at the bottom."""
    db=min(db,10)
    for (a,x),(b,y) in zip(SCALE,SCALE[1:]):
        if db>=b: return y+(x-y)*(db-b)/(a-b)
    return 1.
def curl(x,y,f,w,amount=1.2,where=.62,r=.9,lift=.0,phase=0,breathe=.12):
    """A sheet whose right end curls up, and breathes a little."""
    e=w*(where-.5)+breathe*math.sin(f*.07+phase); X,Z=rolled(x,e,r*amount); return X,y,Z+lift
def waves(x,y,f,a=.25,k=1.1,sp=.12,phase=0): return x,y,a*(1+np.sin(k*x-f*sp+phase))
