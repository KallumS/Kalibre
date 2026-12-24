exec(open("null.py").read())
import sys,glob
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n=sys.argv[1]; w=sys.argv[2] if len(sys.argv)>2 else "Cubase from DAWproject"; M=C+n+"/"+w+"/Mixdown/"
P=lambda x:(round(float(db(np.abs(x).max()+1e-15)),1),round(float(db(np.sqrt(np.mean(x**2))+1e-15)),1))
A,r=read(C+n+"/Kalibre WAV 32.wav"); B,_=read(M+"Cubase WAV 32.wav"); m=min(len(A),len(B)); D=A[:m]-B[:m]
print(n,"mix, what's left (peak, rms): all of it",P(D)," from 1 s",P(D[r:])," from 8 s",P(D[8*r:]),"same to the bit",round(100*float(np.mean(np.all(D[r:]==0,axis=1))),1),"%")
if "3 Both" in n:
    t=lambda x:read(glob.glob(M+f"exact - * - {x}.wav")[0])[0]; k=lambda x:read(C+n+f"/tracks/Kalibre - {x}.wav")[0]
    print("  Keys + Voice with their echo:",P((k("Keys")+k("Voice"))-(t("Keys")+t("Voice")+t("Echo"))))
if "1 MIDI" in n:
    t=lambda x:read(glob.glob(M+f"exact - * - {x}.wav")[0])[0]; k=lambda x:read(C+n+f"/tracks/Kalibre - {x}.wav")[0]
    s=sum(k(x)-t(x) for x in("Bass","Keys","Pluck")); print("  Bass, Keys and Pluck together: from 1 s",P(s[r:])," from 8 s",P(s[8*r:]))
