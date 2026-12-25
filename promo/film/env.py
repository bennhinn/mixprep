"""How loud every stem is at 30 moments a second, the way MixPrep's own meters follow it.
python env.py <folder with the stems>"""
import json, numpy as np, sys
from scipy.io import wavfile
from pathlib import Path
HERE=Path(__file__).resolve().parent; d=Path(sys.argv[1]); st=json.load(open(HERE/'../capture/shots/mixed.json')); avg=[];pk=[]
for s in st:
    sr,x=wavfile.read(d/s['raw']); x=x.astype('f8')/2**31; x=x if x.ndim>1 else x[:,None]; n=sr//30; k=len(x)//n; b=x[:k*n].reshape(k,n,-1); e=(b**2).mean(1).max(1); p=np.abs(b).max((1,2)); a=0; A=[];P=[];q=0
    for i in range(k): a+=(e[i]-a)*.14; q=max(p[i],q*.8); A.append(10*np.log10(a+1e-10)); P.append(20*np.log10(q+1e-6))
    avg.append(A); pk.append(P)
np.savez(HERE/'env.npz',avg=np.array(avg),pk=np.array(pk)); print(np.array(avg).shape)
