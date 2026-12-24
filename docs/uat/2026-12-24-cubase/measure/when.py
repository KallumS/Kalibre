exec(open("null.py").read())
import sys,glob,json
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n=sys.argv[1]; d=C+n+"/"+(sys.argv[2] if len(sys.argv)>2 else "Cubase from DAWproject")+"/Mixdown/"
S=json.load(open(C+f"{n}/{n}.kalibre"))
for k in sorted(glob.glob(C+n+"/tracks/Kalibre - *.wav")):
    t=k.split(" - ")[-1][:-4]; g=[f for f in os.listdir(d) if f.startswith("exact") and f.endswith(" "+t+".wav")][0]
    A,r=read(k); B,_=read(d+g); D=A-B; m=np.abs(D).max(1); on=np.nonzero(m>10**(-90/20))[0]
    q=int(.125*r); rows=[float(db(m[i:i+q].max())) for i in range(0,len(m)-q+1,q)]
    print(t,"first over -90 dB at",round(on[0]/r,5) if len(on) else None); print("  "," ".join(f"{x:.0f}" for x in rows[:64]))
    for i in list(range(0,8)):   # each of the first beats: best lag of a short piece
        a=A[int(i*.5*r):int((i*.5+.12)*r),0]; b0=int(i*.5*r)
        best=min(range(-64,65),key=lambda L:(np.sum((a-B[b0+L:b0+L+len(a),0])**2) if b0+L>=0 and b0+L+len(a)<=len(B) else 1e9))
        b=B[b0+best:b0+best+len(a),0]; e=lambda x:float(db(np.sqrt(np.mean(x**2))+1e-15)); print(f"   beat {i}: lag {best:+d}, left {e(a-b):.0f} of {e(a):.0f}",end="")
    print()
