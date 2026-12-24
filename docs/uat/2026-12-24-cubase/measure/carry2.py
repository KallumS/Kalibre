import runpy,sys,io,contextlib
with contextlib.redirect_stdout(io.StringIO()): g=runpy.run_path("carry.py")
import numpy as np
K,C,sr=g["K"],g["C"],g["sr"]; sec=g["sec"]
def on(x,t=.1,gap=2400):
    i=np.flatnonzero(np.abs(x[:,0])>t); return i[np.r_[True,np.diff(i)>gap]] if i.size else i
for n,b,l in (("Track delay",66,4),("Tempo change",90,8),("Mute line",36,4),("Warped",60,4)):
    a,e=int(sec(b)*sr),int(min(sec(b+l+1.9),60)*sr); print(n,"K",on(K[a:e]).tolist(),"\n   C",on(C[a:e]).tolist())
a=int(18*sr)
