import os
# bwnine2.py [Bitwig's WAV] : song 8, stretch by stretch, Bitwig's moved by whole samples (up to 2) where that fits better; hits compared
import sys,os,json
sys.path.insert(0,os.path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat"))
import numpy as np, struct
H=os.path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); D=os.path.expanduser("~/Documents/Kalibre Share/Bitwig tests/8 All nine 48/"); sr=48000
def read(p):
    b=open(p,"rb").read(); i=12
    while i<len(b):
        k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
        if k==b"fmt ": assert struct.unpack("<I",b[i+12:i+16])[0]==sr,p
        if k==b"data": return np.frombuffer(b[i+8:i+8+n],"<f4").reshape(-1,2).astype(float)
        i+=8+n+(n&1)
db=lambda v:20*np.log10(max(v,1e-10)); rms=lambda x:float(np.sqrt(np.mean(x**2)))
K=read(D+"Kalibre WAV 32.wav"); X=read(D+(sys.argv[1] if len(sys.argv)>1 else "dp/a/8 All nine 48 dp a Master.wav"))
print(len(K),len(X))
for n,b,l in json.load(open(H+"/songs.json"))["8 All nine 48"]["slots"]:
    a=int(b/2*sr)-(4800 if n=="Track early" else 0); e=int((b+l+1.5)/2*sr) if l<14 else int(64.4*sr)
    r=[]
    for s in range(-2,3):
        p,q=max(a,2),min(e,len(X)-2,len(K)-2); r.append((rms(K[p:q]-X[p+s:q+s]),s,float(np.abs(K[p:q]-X[p+s:q+s]).max())))
    d,s,pk=min(r); print(f"{n:16} level {db(rms(K[a:e])):7.2f} {db(rms(X[a:e])):7.2f}  Bitwig later by {s:+d}  left peak {db(pk):7.1f} average {db(d):7.1f}")
