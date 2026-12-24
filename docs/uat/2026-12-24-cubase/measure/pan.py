exec(open("null.py").read())
import json,sys
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n="0 Pan and faders "+sys.argv[1]
A,ra=read(C+f"{n}/Kalibre WAV 32.wav"); B,rb=read(sys.argv[2] if len(sys.argv)>2 else C+f"{n}/Cubase from DAWproject/Mixdown/Cubase WAV 32.wav")
print(ra,rb,len(A),len(B)); slots=[s for s in json.load(open("songs.json"))[n]["slots"]] if isinstance(json.load(open("songs.json"))[n],dict) else None
N=int(1.5*ra); e=lambda x:db(np.sqrt(np.mean(x**2)))
for i in range(min(len(A),len(B))//N):
    a,b=A[i*N:i*N+N],B[i*N:i*N+N]
    if np.abs(a).max()<1e-6: continue
    print(f"{i:2d} {str(slots[i]) if slots else '':34s} L K {e(a[:,0]):8.3f} C {e(b[:,0]):8.3f}  R K {e(a[:,1]):8.3f} C {e(b[:,1]):8.3f}  peak left {db(np.abs(a-b).max()):.1f}")
