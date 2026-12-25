"""Renders part of the film. Frames that are there already are skipped, so it can be stopped and started again.
python seq.py <out> <width> <samples> <step> <offset> shot[:from-to] ..."""
import sys,os,time,importlib; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import kit,bpy
out,w,spp,step,off=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]),int(sys.argv[5]); os.makedirs(out,exist_ok=True)
LEN={'s1':72,'s2':72,'s3':72,'s4':72,'s5':72,'s6':72,'s7':72,'s8':74}
for a in sys.argv[6:]:
    s,_,r=a.partition(':'); lo,hi=[int(x) for x in r.split('-')] if r else (0,LEN[s]); todo=[f for f in range(lo,hi) if f%step==off and not os.path.exists(f'{out}/{s}_{f:03d}.png')]
    if not todo: continue
    importlib.import_module(s).build(); kit.ready(w,round(w*9/16),spp); r=bpy.context.scene.render; r.threads_mode='FIXED'; r.threads=int(os.environ.get('THREADS',os.cpu_count())); bpy.context.scene.cycles.use_animated_seed=True
    for f in todo:
        t=time.time(); p=f'{out}/{s}_{f:03d}.png'
        if os.path.exists(p): continue
        kit.render(f,out+f'/.{s}_{f:03d}_{off}.png'); os.replace(out+f'/.{s}_{f:03d}_{off}.png',p); print('T',s,f,round(time.time()-t,1),flush=True)
print('DONE',flush=True)
