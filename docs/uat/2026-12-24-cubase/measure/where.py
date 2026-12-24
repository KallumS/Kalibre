exec(open("null.py").read())
import sys
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n=sys.argv[1]; M=C+n+"/Cubase from DAWproject/Mixdown/"
def show(a,b,l):
    A,r=read(a);B,_=read(b);m=min(len(A),len(B));d=np.abs(A[:m]-B[:m]).max(axis=1);s=r//8
    print(l,"every eighth note:"," ".join("%d"%db(d[i:i+s].max()+1e-15) for i in range(0,m-s+1,s)))
f="Cubase WAV 32.wav"
show(M+"first WAV 32.wav",M+f,"Cubase first/32"); show(M+"Cubase WAV 24.wav",M+f,"Cubase 24/32"); show(M+"Cubase WAV 16.wav",M+f,"Cubase 16/32"); show(M+"Cubase WAV 16.wav",M+"Cubase FLAC 16.flac","Cubase WAV16/FLAC16"); show(M+"Cubase FLAC 24.flac",M+"Cubase FLAC 16.flac","Cubase FLAC24/FLAC16")
