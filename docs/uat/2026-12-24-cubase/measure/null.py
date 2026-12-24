exec(open(__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat/measure.py")).read().split('if __name__')[0])
import os
def cmpf(a,b,label=""):
    A,ra=read(a); B,rb=read(b); k,r,n=null(A,B); p=np.abs(r).max(); e=lambda x:db(np.sqrt(np.mean(x**2)))
    print(f"{label:34s} {ra}/{rb} len {len(A)}/{len(B)} late {k:+d} peaks {db(np.abs(A).max()):.2f}/{db(np.abs(B).max()):.2f} rms {e(A):.3f}/{e(B):.3f} left: peak {db(p):.1f} rms {e(r):.1f}")
    return A,B,r
