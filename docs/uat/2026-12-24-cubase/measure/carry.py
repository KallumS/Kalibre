# carry.py: what a DAWproject carries. "4 Carry 48" has one thing per stretch; each stretch of Kalibre's mix against the same stretch of Cubase's
import os,json,wave,struct,numpy as np
H=os.path.dirname(os.path.abspath(__file__)); D=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/4 Carry 48/")
def read(p):
    b=open(p,"rb").read(); i=12
    while i<len(b):
        k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
        if k==b"fmt ": ch,sr=struct.unpack("<HI",b[i+10:i+16])
        if k==b"data": return np.frombuffer(b[i+8:i+8+n],"<f4").reshape(-1,ch).astype(float),sr
        i+=8+n+(n&1)
db=lambda v:20*np.log10(max(v,1e-10)); rms=lambda x:np.sqrt((x**2).mean()) if x.size else 0
K,sr=read(D+"Kalibre WAV 32.wav"); C,_=read(D+"Cubase from DAWproject/Mixdown/Cubase WAV 32.wav"); print(len(K),len(C),sr)
def sec(b): return b/2 if b<=92 else 46+(b-92)*.4
for n,b,l in json.load(open(H+"/songs.json"))["4 Carry 48"]["slots"]:
    a,e=int(sec(b)*sr),int(min(sec(b+l+1.9),60)*sr); k,c=K[a:e],C[a:e]
    N=2*len(k); x=np.fft.irfft(np.conj(np.fft.rfft(k[:,0],N))*np.fft.rfft(c[:,0],N),N); j=int(np.argmax(np.abs(x))); lag=j if j<N//2 else j-N
    corr=x[j]/max(1e-12,np.sqrt((k[:,0]**2).sum()*(c[:,0]**2).sum()))
    s=np.roll(c,-lag,0); q=len(k)//8; steps=lambda y:" ".join(f"{db(rms(y[i*q:(i+1)*q])):6.1f}" for i in range(8))
    print(f"{n:16} level {db(rms(k)):7.3f} {db(rms(c)):7.3f}  Cubase late {lag:+d} alike {corr:+.4f}  left as is: peak {db(np.abs(k-c).max()):7.1f} rms {db(rms(k-c)):7.1f}  lined up {db(rms(k-s)):7.1f}")
    if db(rms(k-c))>-90: print("    Kalibre",steps(k),"\n    Cubase ",steps(c))
