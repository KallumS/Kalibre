# bwfade.py make | read FILE : a 0.4 s fade in, said in beats and in seconds, at 100 and at 150
import sys,os,zipfile
inside=len(sys.argv)>(2 if sys.argv[1]=="make" else 3)   # said on the clip inside
exec(open("/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december/bwinto.py").read().split("V=[")[0])
if sys.argv[1]=="make":
    s=open("/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december/bwinto.py").read(); head=s[s.index("    x='<?xml"):s.index("    n=0")]; tail=s[s.index("    x+='</Clips></Lanes></Lanes>"):s.index("else:\n    sys.path")]
    ns=dict(B=B,N=N,zipfile=zipfile); exec("if 1:\n"+head,ns); x=ns["x"]
    for j,bpm in enumerate((100,150)):
        for k,u in enumerate(("beats","seconds")):
            f=.4*bpm/60 if u=="beats" else .4; x+=f'<Clip time="{j*48+k*4}" duration="3" name="f{j}{k}" contentTimeUnit="beats" playStart="0"><Clips id="q{j}{k}"><Clip time="0" duration="3" contentTimeUnit="seconds" playStart="0.7" fadeTimeUnit="{u}" fadeInTime="{f}" fadeOutTime="0"><Audio channels="2" duration="4" sampleRate="48000" algorithm="raw" id="w{j}{k}"><File path="audio/noise-48.wav"/></Audio></Clip></Clips></Clip>' if inside else f'<Clip time="{j*48+k*4}" duration="3" name="f{j}{k}" contentTimeUnit="seconds" playStart="0" fadeTimeUnit="{u}" fadeInTime="{f}" fadeOutTime="0"><Audio channels="2" duration="4" sampleRate="48000" algorithm="raw" id="w{j}{k}"><File path="audio/noise-48.wav"/></Audio></Clip>'
    ns["x"]=x; exec("if 1:\n"+tail.replace("into 3.dawproject","fades inside.dawproject" if inside else "fades.dawproject"),ns)
else:
    s=open("/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december/bwinto.py").read(); exec("if 1:\n"+s[s.index("    sys.path.insert"):s.index("    S,X=read(N)")])
    X=read(sys.argv[2]); S=read(N)[33600 if inside else 0:]
    for j,bpm in enumerate((100,150)):
        for k,u in enumerate(("beats","seconds")):
            a=round((k*4*.6 if j==0 else 48*.6+k*4*.4)*48000); e=[np.sqrt(np.mean(X[a+i:a+i+480]**2)/np.mean(S[i:i+480]**2)) for i in range(0,48000,480)]; print(bpm,u,"whole after",next(i for i,v in enumerate(e) if v>.995)*.01,"s; half way",next(i for i,v in enumerate(e) if v>.5)*.01)
