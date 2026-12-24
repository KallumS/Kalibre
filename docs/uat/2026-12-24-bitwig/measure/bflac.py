import os
exec(open(os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat/measure.py").read().split('if __name__')[0])
D=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests/2 Audio 48 centre/dp/"
W,_=read(D+"a/Master.wav"); 
for l,f in(("flac16",D+"b/2 Audio 48 centre dp b Master.flac"),("flac24",D+"a/Master.flac")):
    F,_=read(f); d=F-W; q=32768 if l=="flac16" else 8388608; e=d*q
    print(l,"error in steps: mean",e.mean(0),"max",np.abs(e).max(),"slope against the sound",float((d*W).sum()/(W*W).sum()))
    for lo,hi in((0,1e-3),(1e-3,1e-2),(1e-2,.1),(.1,1)): m=(np.abs(W)>=lo)&(np.abs(W)<hi); print("  loudness",lo,hi,"rms error in steps",float(np.sqrt((e[m]**2).mean())),"mean",float(e[m].mean()), "mean, sign of the sound",float((e[m]*np.sign(W[m])).mean()))
    i=np.argsort(-np.abs(e[:,0]))[:5]; print([(int(k),float(W[k,0]*q),float(F[k,0]*q)) for k in i])
