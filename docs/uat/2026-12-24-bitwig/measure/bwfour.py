# bwfour.py SONG [Bitwig's WAV] [Kalibre's WAV] : like bwnine2.py for any song; and the tempo's stretch hit by hit, in samples late
import sys,os,json
H=os.path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); sys.path.insert(0,os.path.dirname(H)+"/23-december/audio-uat")
import numpy as np, struct
sr=48000
def read(p):
    b=open(p,"rb").read(); i=12
    while i<len(b):
        k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
        if k==b"data": return np.frombuffer(b[i+8:i+8+n-n%8],"<f4").reshape(-1,2).astype(float)
        i+=8+n+(n&1)
db=lambda v:20*np.log10(max(v,1e-10)); rms=lambda x:float(np.sqrt(np.mean(x**2)))
song,x,k=sys.argv[1:4]; K,X=read(k),read(x); print(len(K),len(X))
slots=json.load(open(H+"/songs.json"))[song]["slots"] if song[0] in "89" else [["All",0,26]]
for n,b,l in slots:
    a=int(b/2*sr)-(4800 if n=="Track early" else 0); e=int((b+l+1.5)/2*sr) if l<14 else int(64.4*sr)
    if song[0] not in "89": e=min(len(K),len(X))-4
    r=[]
    for s in range(-2,3):
        p,q=max(a,2),min(e,len(X)-2,len(K)-2); r.append((rms(K[p:q]-X[p+s:q+s]),s,float(np.abs(K[p:q]-X[p+s:q+s]).max())))
    d,s,pk=min(r); print(f"{n:16} level {db(rms(K[a:e])):7.2f} {db(rms(X[a:e])):7.2f}  later by {s:+d}  left peak {db(pk):7.1f} average {db(d):7.1f}")
def hits(y):
    y=np.abs(y[:,0]); t=.3*y.max(); w=np.flatnonzero(y>t); return w[np.r_[True,np.diff(w)>2400]] if len(w) else w
if song[0] in "89":
    a,e=51*sr,int(64.4*sr); h,g=hits(K[a:e]),hits(X[a:e]); print("hits",len(h),len(g)); print("late",[int(y-x) for x,y in zip(h,g)] if len(h)==len(g) else (list(h/sr+51),list(g/sr+51)))
