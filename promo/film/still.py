"""Single frames to look at, in stills/. python still.py <shot> <frame,frame,...> <width> <samples>"""
import os,sys,time,importlib; sys.path.insert(0,__file__.rsplit('/',1)[0])
import kit
shot,frames,w,spp=sys.argv[1],[int(x) for x in sys.argv[2].split(',')],int(sys.argv[3]),int(sys.argv[4])
os.makedirs(kit.HERE+'/stills',exist_ok=True); t=time.time(); importlib.import_module(shot).build(); kit.ready(w,w*9//16,spp,shutter=.5 if spp>=16 else 0); print('built',round(time.time()-t,1),flush=True)
for f in frames: t=time.time(); kit.render(f,f'{kit.HERE}/stills/{shot}_{f:03d}.png'); print('frame',f,round(time.time()-t,1),flush=True)
