import sys; src=open("score.py").read().split("def main")[0].replace("os.path.abspath(__file__)","'"+"/private/tmp/claude-501/s/498882769222/scratchpad/mp3/x'"); exec(src)
# noise in the 12 ms before each click, and the 12 ms after it
r=np.fromfile("in/castanets.f32",np.float32).reshape(-1,2).astype(float); sr=44100
for k in (128,192,320):
    for name,cmd in (("old",["./enc-old"]),("new",["./enc-new"]),("new, long only",["env","SHARP=1e9","./enc-new"]),("lame",None)):
        subprocess.run(cmd+["in/castanets.f32","44100",str(k),"p.mp3"] if cmd else ["lame","--quiet","--scale","1","-b",str(k),"in/castanets.f32.wav","p.mp3"],check=True)
        o=dec("p.mp3"); L=lag(r,o); d=o[L:]; n=min(len(d),len(r)); d=d[:n]-r[:n]; a=[];b=[]
        for i in range(3,38):
            p=int((.2+.29*i)*sr); a.append((d[p-900:p-130]**2).mean()); b.append((d[p:p+530]**2).mean())
        print(k,f"{name:15s} 3-20 ms before {10*np.log10(np.mean(a)):6.1f} dB, during {10*np.log10(np.mean(b)):6.1f}")
