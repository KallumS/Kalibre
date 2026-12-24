exec(open("null.py").read())
import sys,glob
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/"); n=sys.argv[1]; d=C+n+"/"+(sys.argv[2] if len(sys.argv)>2 else "Cubase from DAWproject")+"/Mixdown/"
for k in sorted(glob.glob(C+n+"/tracks/Kalibre - *.wav")):
    t=k.split(" - ")[-1][:-4]; g=[f for f in os.listdir(d) if f.startswith("exact") and f.endswith(" "+t+".wav")]
    for f in g: cmpf(k,d+f,t)
    if not g: print(t,"no Cubase file")
