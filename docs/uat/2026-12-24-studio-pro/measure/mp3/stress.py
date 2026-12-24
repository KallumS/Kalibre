import sys; src=open("score.py").read().split("def main")[0].replace("os.path.abspath(__file__)","'"+"/private/tmp/claude-501/s/498882769222/scratchpad/mp3/x'"); exec(src); import itertools
os.makedirs("st",exist_ok=True); r=np.random.default_rng(5); n=48000; t=np.arange(n)
def two(a,b=None): return np.stack([a,a if b is None else b],1)
S={"silence":two(np.zeros(n)),"dc":two(np.full(n,1.)),"square":two(np.sign(np.sin(t*.01))),"square high":two(np.sign(np.sin(t*1.1))),"noise":r.uniform(-1,1,(n,2)),"tiny":r.normal(0,1e-6,(n,2)),
 "clicks":two((t%5000==777)*1.),"one side":two(np.zeros(n),.9*np.sin(t*.1)),"opposite":two(.9*np.sin(t*.05),-.9*np.sin(t*.05)),"gated":r.uniform(-1,1,(n,2))*(((t//3000)%2)[:,None]),"low":two(np.sin(t*.004)),"nyquist":two((-1.)**t),"steps":r.uniform(-1,1,(n,2))*np.repeat(10**r.uniform(-6,0,n//500),500)[:,None]}
def one(j):
    (name,x),rate,k,mono=j; f=f"st/{name.replace(' ','')}-{rate}-{k}-{mono}"; x.astype(np.float32).tofile(f+".f32"); out=[]
    p=subprocess.run(["./enc-san",f+".f32",str(rate),str(k),f+".mp3"]+(["m"] if mono else []),capture_output=True,text=True)
    if p.returncode or p.stderr: return [f+": "+p.stderr[:400]]
    b=open(f+".mp3","rb").read(); at=0; fr=0
    while at<len(b):
        if b[at]!=0xff: out.append(f"{f}: lost at {at}"); break
        at+=144000*k//rate+((b[at+2]>>1)&1); fr+=1
    want=(n+1100+1151)//1152
    if fr!=want or at!=len(b): out.append(f"{f}: {fr} frames for {want}, {at} of {len(b)}")
    ref=None
    for d,cmd in (("ffmpeg",["ffmpeg","-v","warning","-xerror","-i",f+".mp3","-f","f32le","-ac","2",f+".a"]),("lame",["lame","--quiet","--decode",f+".mp3",f+".wav"]),("apple",["afconvert","-f","WAVE","-d","LEF32",f+".mp3",f+"-m.wav"])):
        q=subprocess.run(cmd+([] if d!="ffmpeg" else ["-y"]),capture_output=True,text=True)
        if q.returncode or (q.stderr.strip() and "Estimating duration" not in q.stderr and "Skipping" not in q.stderr): out.append(f"{f} {d}: {q.stderr.strip()[:160]}")
    y=np.fromfile(f+".a",np.float32).reshape(-1,2); ref=x if not mono else two(x[:,0]); d=y[1057:1057+n-1200]; e=d-ref[:len(d)] if len(d)<=n else 0
    if not np.isfinite(y).all() : out.append(f+" not finite")
    if k==320: out.append(("  ",name,rate,mono,"sound %.1f noise %.1f"%(10*np.log10((ref**2).mean()+1e-20),10*np.log10((e**2).mean()+1e-20))))
    return out
jobs=[(s,rate,k,m) for s in S.items() for rate in (32000,44100,48000) for k,m in ((32,1),(64,0),(128,0),(192,1),(320,0),(320,1))]
if len(sys.argv)>1: jobs=[j for j in jobs if j[1]==int(sys.argv[1])]
with ThreadPoolExecutor(7) as ex:
    bad=0
    for o in ex.map(one,jobs):
        for l in o:
            if isinstance(l,tuple): 
                if l[2]==48000 and not l[3]: print(*l)
            else: bad+=1; print(l) if bad<25 else 0
print(len(jobs),"files,",bad,"faults")
