import os
# bw.py SONG [dp|hand] : Bitwig's exports against Kalibre's: the mix and each track, then every format against its own 32-bit
exec(open(os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat/measure.py").read().split('if __name__')[0])
import os,sys,glob
B=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests/"; n=sys.argv[1]; w=sys.argv[2] if len(sys.argv)>2 else "dp"; D=f"{B}{n}/"
e=lambda x:float(db(np.sqrt(np.mean(x**2))+1e-15)); p=lambda x:float(db(np.abs(x).max()+1e-15))
def find(ps,ext,t):
    g=[f for f in glob.glob(f"{D}{w}/{ps}/*.{ext}") if os.path.basename(f)[:-len(ext)-1].lower().endswith(t.lower())]; return g[0] if g else None
def cmp(a,b,l,resample=False):
    if not a or not b or not os.path.exists(a): print(f"  {l:40s} no file"); return
    X,ra=read(a); Y,rb=read(b)
    if ra==2*rb: m=len(X)//2; F=np.fft.rfft(X[:2*m],axis=0)[:m//2+1]; F[-1]=0; X=np.fft.irfft(F,m,axis=0)/2; l+=" (at 48)"
    elif ra!=rb: print(f"  {l:40s} rates {ra}/{rb}"); return
    if X.shape[1]!=Y.shape[1]: Y=np.repeat(Y[:,:1],2,1) if Y.shape[1]==1 else Y; X=np.repeat(X[:,:1],2,1) if X.shape[1]==1 else X
    k,r,m=null(X,Y); s=min(len(r),rb); q=min(len(X),len(Y)); d=X[:q]-Y[:q]
    print(f"  {l:40s} len {len(X)}/{len(Y)} late {k:+d} level {e(X):.3f}/{e(Y):.3f} ({e(Y)-e(X):+.3f}) left {p(r):.1f}/{e(r):.1f}  as they lie {p(d):.1f}/{e(d):.1f}  after 1 s {p(d[rb:]):.1f}/{e(d[rb:]):.1f}")
print(n,w); K=D+"Kalibre "
cmp(K+"WAV 32.wav",find("a","wav","master"),"Mix, Kalibre v Bitwig")
for k in sorted(glob.glob(D+"tracks/Kalibre - *.wav")): t=k.split(" - ")[-1][:-4]; cmp(k,find("a","wav",t),t)
for ps,ext,f in(("a","flac","FLAC 24.flac"),("a","mp3","MP3 320.mp3"),("b","wav","WAV 24.wav"),("b","flac","FLAC 16.flac"),("c","wav","WAV 16.wav")):
    b=find(ps,ext,"master")
    if not b: continue
    print(f); cmp(find("a","wav","master"),b,"Bitwig v its own 32"); cmp(K+"WAV 32.wav",K+f,"Kalibre v its own 32"); cmp(K+f,b,"Kalibre v Bitwig")
