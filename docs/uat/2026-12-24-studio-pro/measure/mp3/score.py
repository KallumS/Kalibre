# score.py <name> ... : each encoder's MP3 of each song, beside the song. A listening model of its own (Bark bands, spreading,
# tones 18 dB and noise 6 dB under), written apart from the encoder's, so neither marks its own work.
import sys,os,subprocess,json
sys.path.insert(0,"/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/py")
import numpy as np
from concurrent.futures import ThreadPoolExecutor
H=os.path.dirname(os.path.abspath(__file__))
def dec(f):
    r=subprocess.run(["ffmpeg","-v","error","-i",f,"-f","f32le","-ac","2","-"],capture_output=True); 
    if r.stderr: print(f,r.stderr.decode()[:200])
    return np.frombuffer(r.stdout,np.float32).reshape(-1,2).astype(float)
def lag(a,b):
    n=min(len(a),len(b),1<<18); A=np.fft.rfft(a[:n,0],2*n); B=np.fft.rfft(b[:n,0],2*n)
    c=np.fft.irfft(B*np.conj(A)); k=int(np.argmax(c)); return k if k<n else k-2*n
def fr(x,N,hop): return np.lib.stride_tricks.sliding_window_view(x,N)[::hop]
def bark(f): return 13*np.arctan(.00076*f)+3.5*np.arctan((f/7500)**2)
def score(ref,out,sr):
    k=lag(ref,out); 
    if k<0: ref=ref[-k:]; k=0
    n=min(len(ref),len(out)-k); r=ref[:n]; d=out[k:k+n]-r
    N=2048; hop=1024; w=np.hanning(N); f=np.fft.rfftfreq(N,1/sr); z=bark(f); nb=48; b=np.minimum((z*2).astype(int),nb-1)
    M=np.zeros((nb,len(f))); M[b,np.arange(len(f))]=1
    dz=(np.arange(nb)[:,None]-np.arange(nb)[None])/2.; t=1.05*dz+.474; S=10**((15.811389+7.5*t-17.5*np.sqrt(1+t*t))/10); S/=S.sum(1,keepdims=True)
    fc=np.array([f[b==i].mean() if (b==i).any() else 0 for i in range(nb)])/1000; ok=(fc>.05)&(fc<16)
    with np.errstate(all="ignore"): ath=3.64*fc**-.8-6.5*np.exp(-.6*(fc-3.3)**2)+1e-3*fc**4
    athp=10**((ath-96)/10)*(w.sum()/2)**2
    nm=[]
    for c in (0,1):
        P=np.abs(np.fft.rfft(fr(r[:,c],N,hop)*w))**2; Q=np.abs(np.fft.rfft(fr(d[:,c],N,hop)*w))**2
        E=P@M.T; W=M.sum(1); G=np.exp(np.log(P+1e-20)@M.T/np.maximum(W,1)); flat=G/np.maximum(E/np.maximum(W,1),1e-20)
        ton=np.clip(-10*np.log10(flat)/18,0,1); thr=(E*10**(-(6+12*ton)/10))@S.T; thr=np.maximum(thr,athp)
        live=E.sum(1)>1e-6; nm.append(10*np.log10((Q@M.T+1e-20)/thr)[live][:,ok])
    nm=np.concatenate(nm); 
    A=(np.abs(np.fft.rfft(fr(r[:,0],N,hop)*w))**2).mean(0); B=(np.abs(np.fft.rfft(fr((r+d)[:,0],N,hop)*w))**2).mean(0)
    sp=[]
    for lo,hi in ((40,100),(500,1500),(4000,6000),(7000,9000),(11000,14000),(15000,16000),(17000,18500),(19000,20000)):
        m=(f>=lo)&(f<hi); sp.append(10*np.log10(B[m].sum()/A[m].sum()))
    # heard: mean over time of the total noise over what's hidden, in dB
    return [10*np.log10(np.mean(10**(nm/10))), nm.mean(), 100*(nm>0).mean(), np.percentile(nm,99), 10*np.log10((d**2).mean()/(r**2).mean())]+sp
def encode(kind,raw,sr,k,out):
    if kind=="lame": subprocess.run(["lame","--quiet","-r","-s",str(sr/1000),"--bitwidth","32","--little-endian","--float" if False else "--signed","-b",str(k),raw+".s32",out],check=True)
    elif kind=="lamewav": subprocess.run(["lame","--quiet","-b",str(k),raw+".wav",out],check=True)
    else: subprocess.run([H+"/"+kind,raw,str(sr),str(k),out],check=True)
def main(kinds,songs,rates):
    def one(j):
        s,kind,k=j; raw=f"{H}/in/{s}.f32"; sr=int(open(raw+".rate").read()); out=f"{H}/out/{os.environ.get("TAG","")}{s}-{kind}-{k}.mp3"
        encode(kind,raw,sr,k,out); return score(np.fromfile(raw,np.float32).reshape(-1,2).astype(float),dec(out),sr)
    jobs=[(s,kind,k) for k in rates for s in songs for kind in kinds]
    with ThreadPoolExecutor(3) as ex: res=list(ex.map(one,jobs))
    print(f"{'':34s} heard  mean  over%   p99  null |   70   1k    5k    8k  12k  15k5  18k  19k5")
    for j,r in zip(jobs,res): print(f"{j[2]} {j[0][:18]:18s} {j[1]:10s} "+" ".join(f"{v:5.1f}" for v in r[:5])+" | "+" ".join(f"{v:5.2f}" for v in r[5:]))
    for k in rates:
        for kind in kinds:
            a=np.array([r for j,r in zip(jobs,res) if j[1]==kind and j[2]==k]); print(f"{k} ALL {kind:10s}"+" "*15+" ".join(f"{v:5.1f}" for v in a.mean(0)[:5])+" | "+" ".join(f"{v:5.2f}" for v in np.abs(a[:,5:]).mean(0)))
if __name__=="__main__":
    a=[x for x in sys.argv[1:] if "=" not in x]; o=dict(x.split("=") for x in sys.argv[1:] if "=" in x)
    songs=sorted(x[:-4] for x in os.listdir(H+"/in") if x.endswith(".f32")); songs=[s for s in songs if o.get("song","") in s]
    main(a,songs,[int(x) for x in o.get("k","128,192,320").split(",")])
