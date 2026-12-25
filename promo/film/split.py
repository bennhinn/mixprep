"""Divides the film's frames over machines, so that they can be rendered at the same time.
python split.py <part> <parts>   the frames of one part, the way seq.py takes them: s3:58-72 s4:0-18
python split.py plan <file>      the settings in render.json, checked, as lines for GitHub Actions
python split.py check <folder>   stops with an error if a frame of the film is missing"""
import sys,json,os
LEN={'s1':72,'s2':72,'s3':72,'s4':72,'s5':72,'s6':72,'s7':72,'s8':74}
ALL=[(s,f) for s,n in LEN.items() for f in range(n)]
def part(i,n):
    mine=ALL[len(ALL)*i//n:len(ALL)*(i+1)//n]; out=[]
    for s in LEN:
        f=[b for a,b in mine if a==s]
        if f: out.append(f'{s}:{f[0]}-{f[-1]+1}')
    return ' '.join(out)
if __name__=='__main__':
    if sys.argv[1]=='plan':
        o=json.load(open(sys.argv[2])); w,q,n=int(o['width']),int(o['samples']),int(o['machines'])
        if not (160<=w<=3840 and w%16==0 and 1<=q<=256 and 1<=n<=100): sys.exit('render.json: width 160 to 3840 in steps of 16, samples 1 to 256, machines 1 to 100')
        print(f'width={w}\nsamples={q}\nmachines={n}\nparts={json.dumps(list(range(n)))}')
    elif sys.argv[1]=='check':
        have={os.path.splitext(x)[0] for x in os.listdir(sys.argv[2])}; gone=[f'{s}_{f:03d}' for s,f in ALL if f'{s}_{f:03d}' not in have]
        if gone: sys.exit(f'{len(gone)} frames are missing: '+' '.join(gone[:20]))
        print(len(ALL),'frames, all there')
    else: print(part(int(sys.argv[1]),int(sys.argv[2])))
