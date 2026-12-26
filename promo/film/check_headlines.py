"""From which frame each headline is complete and inside the picture, and its smallest distance from the edge in percent.
python check_headlines.py s1 s2 ..."""
import os,sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import importlib,kit,bpy
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view as wv
bag=[]; L0=kit.letters
def L(text,*a,**k):
    r=L0(text,*a,**k)
    if len(text)>3: bag.append((text,r[1]))
    return r
kit.letters=L
for s in sys.argv[1:]:
    bag.clear(); importlib.import_module(s).build(); kit.ready(1600,900,1); sc=bpy.context.scene
    for text,ls in bag:
        out=[]; full=None
        for f in range(0,72,2):
            sc.frame_set(f); bpy.context.view_layer.update(); m=1; n=0
            for o in ls:
                if o.scale.x<.5: continue
                n+=1
                for c in o.bound_box:
                    q=wv(sc,kit.ST.cam,o.matrix_world@Vector(c)); m=min(m,q.x,1-q.x,q.y,1-q.y)
            if n==len(ls) and m>.01 and full is None: full=f
            if n: out.append(f'{f}:{n}/{m*100:.0f}')
        print('P',s,text,'complete from',full,'|',' '.join(out),flush=True)
