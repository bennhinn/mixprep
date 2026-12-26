"""Looks for a broken frame in a finished render: one unlike both its neighbours, though those two are alike (a number well over 1).
python check_frames.py <frames dir>"""
import sys,os,cv2,numpy as np
from concurrent.futures import ThreadPoolExecutor
from split import LEN as L
EXT='jpg' if any(x.endswith('.jpg') for x in os.listdir(sys.argv[1])) else 'png'
def rd(a): return cv2.resize(cv2.imread(f'{sys.argv[1]}/{a[0]}_{a[1]:03d}.{EXT}'),(400,225),interpolation=cv2.INTER_AREA).astype('f4')
with ThreadPoolExecutor(3) as ex:
    for s,n in L.items():
        x=list(ex.map(rd,[(s,f) for f in range(n)])); m=np.array([i.mean() for i in x]); d=np.array([np.abs(b-a).mean() for a,b in zip(x,x[1:])])
        # a glitch: a frame unlike both neighbours although those two are alike
        g=[(f,round(float(min(d[f-1],d[f])/max(.3,np.abs(x[f+1]-x[f-1]).mean())),2)) for f in range(1,n-1)]; g.sort(key=lambda t:-t[1]); print(s,'brightness',round(m.min(),1),round(m.max(),1),'biggest step in brightness',round(np.abs(np.diff(m)).max(),2),'oddest',g[:2])
