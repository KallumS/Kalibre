# formats.py SONG [folder]: every format: Cubase against its own 32-bit, Kalibre against its own, and one against the other
exec(open("null.py").read())
import sys,glob
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n=sys.argv[1]; F=[f for f in glob.glob(C+n+"/**/Cubase *.*",recursive=True) if (sys.argv[2] if len(sys.argv)>2 else "from DAWproject") in f or "/Mixdown/" in f and "built by hand" not in f and len(sys.argv)<3]
F=[f for f in F if "2-tick" not in f and "six-decimal" not in f]; g={os.path.basename(f)[7:]:f for f in F}
def one(a,b,l):
    A,ra=read(a);B,rb=read(b)
    if ra==2*rb: # a 96 kHz song's MP3 is at 48: the WAV brought to 48 by keeping everything under 24 kHz
        n=len(A)//2; F=np.fft.rfft(A[:2*n],axis=0)[:n//2+1]; F[-1]=0; A=np.fft.irfft(F,n,axis=0)/2; l+=" (at 48)"
    elif ra!=rb: print(f"  {l:44s} rates {ra}/{rb}"); return
    k,r,m=null(A,B); e=lambda x:float(db(np.sqrt(np.mean(x**2))+1e-15)); print(f"  {l:44s} len {len(A)}/{len(B)} late {k:+d}  level {e(A):.3f}/{e(B):.3f} ({e(B)-e(A):+.3f})  peak {float(db(np.abs(A).max())):.2f}/{float(db(np.abs(B).max())):.2f}  left: peak {float(db(np.abs(r).max()+1e-15)):.1f} rms {e(r):.1f}")
for f in("WAV 32.wav","WAV 24.wav","WAV 16.wav","FLAC 24.flac","FLAC 16.flac","MP3 320.mp3","MP3 320 high quality (44.1).mp3","MP3 192.mp3","MP3 128.mp3"):
    if f not in g: continue
    print(f); c=g[f]; k=C+n+"/Kalibre "+f
    if f!="WAV 32.wav": one(g["WAV 32.wav"],c,"Cubase against its own WAV 32")
    if os.path.exists(k):
        if f!="WAV 32.wav": one(C+n+"/Kalibre WAV 32.wav",k,"Kalibre against its own WAV 32")
        one(k,c,"Kalibre against Cubase")
