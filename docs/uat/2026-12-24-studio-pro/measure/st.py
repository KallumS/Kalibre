import os
# st.py SONG [SONG's folder in Studio Pro] : Studio Pro's exports against Kalibre's: the mix, then each format against its own 32-bit and against the other's
R=os.path.expanduser("~")+"/Documents/Kalibre Share/"
exec(open(R+"Kalibre-git/build/scripts/23-december/audio-uat/measure.py").read().split('if __name__')[0])
n=sys.argv[1]; K=f"{R}Studio Pro tests/{n}/Kalibre "; S=os.path.expanduser("~")+f"/Documents/Studio Pro/Songs/{sys.argv[2] if len(sys.argv)>2 else n}/Mixdown/Studio "
e=lambda x:float(db(np.sqrt(np.mean(x**2))+1e-15)); p=lambda x:float(db(np.abs(x).max()+1e-15))
def cmp(a,b,l):
    if not (os.path.exists(a) and os.path.exists(b)): print(f"  {l:34s} no file"); return
    X,ra=read(a); Y,rb=read(b)
    if ra!=rb: print(f"  {l:34s} rates {ra}/{rb}"); return
    k,r,m=null(X,Y); print(f"  {l:34s} {rb} Hz {bits(b)} bits, len {len(X)}/{len(Y)}, late {k:+d}, level {e(X):.3f}/{e(Y):.3f} ({e(Y)-e(X):+.3f}), left peak {p(r):.1f} rms {e(r):.1f}")
print(n); cmp(K+"WAV 32.wav",S+"A.wav","Mix, Kalibre v Studio Pro"); cmp(K+"WAV 32.wav",K+"WAV 32 again.wav","Kalibre twice")
for k,s in(("WAV 24.wav","B.wav"),("WAV 16.wav","C.wav"),("FLAC 24.flac","A.flac"),("FLAC 16.flac","B.flac"),("MP3 320.mp3","A.mp3"),("MP3 192.mp3","B.mp3"),("MP3 128.mp3","C.mp3")):
    if not os.path.exists(S+s): continue
    print(k); cmp(K+"WAV 32.wav",K+k,"Kalibre v its own 32"); cmp(S+"A.wav",S+s,"Studio Pro v its own 32"); cmp(K+k,S+s,"Kalibre v Studio Pro")
