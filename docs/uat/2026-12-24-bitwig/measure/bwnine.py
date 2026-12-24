# nineread.py [Cubase's WAV] : song 8, each stretch of Kalibre's mix against the same of Cubase's (levels, what's left when one is taken from the other, and where the hits fall)
import os,sys,json,struct,array,math
H=os.path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); D=os.path.expanduser("~/Documents/Kalibre Share/Bitwig tests/8 All nine 48/"); sr=48000
def read(p):
    b=open(p,"rb").read(); i=12
    while i<len(b):
        k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
        if k==b"data": a=array.array("f"); a.frombytes(b[i+8:i+8+n]); return a[0::2]
        i+=8+n+(n&1)
db=lambda v:20*math.log10(max(v,1e-10)); rms=lambda x:math.sqrt(sum(v*v for v in x)/max(1,len(x)))
def hits(y):
    top=.3*max(map(abs,y)); o=[]; last=-9999
    for i,v in enumerate(y):
        if abs(v)>top:
            if i-last>2400: o.append(i)
            last=i
    return o
K=read(D+"Kalibre WAV 32.wav"); X=read(D+(sys.argv[1] if len(sys.argv)>1 else "dp/a/8 All nine 48 dp a Master.wav"))
for n,b,l in json.load(open(H+"/songs.json"))["8 All nine 48"]["slots"]:
    a=int(b/2*sr)-(4800 if n=="Track early" else 0); e=int((b+l+1.5)/2*sr) if l<14 else int(64.4*sr); k,c=K[a:e],X[a:e]; m=min(len(k),len(c)); k,c=k[:m],c[:m]; d=[x-y for x,y in zip(k,c)]
    print(f"{n:16} level {db(rms(k)):7.2f} {db(rms(c)):7.2f}  difference peak {db(max(map(abs,d))):7.1f} average {db(rms(d)):7.1f}")
    if any(w in n for w in("oop","Track","Tempo","Warp","trimmed")): h,g=hits(k),hits(c); print("   same hits" if h==g else f"   Kalibre {h}\n   Bitwig  {g}")
