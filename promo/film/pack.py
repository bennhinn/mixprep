"""Frames as JPEG of high quality, a fifth of the size, to send from one machine to another.
python pack.py <folder with png> <folder for jpg>"""
import sys,os,glob
from PIL import Image
from concurrent.futures import ThreadPoolExecutor
a,b=sys.argv[1:3]; os.makedirs(b,exist_ok=True)
def one(p): Image.open(p).convert('RGB').save(f'{b}/{os.path.basename(p)[:-4]}.jpg',quality=95,subsampling=0)
with ThreadPoolExecutor() as ex: n=len(list(ex.map(one,sorted(glob.glob(a+'/s*.png')))))
print(n,'frames',sum(os.path.getsize(x) for x in glob.glob(b+'/*.jpg'))//2**20,'MB')
