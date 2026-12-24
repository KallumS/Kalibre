# export.py [first words of the songs' names…]: every song saved with its knobs turned, its DAWproject, and its files in every format
import sys; sys.path.insert(0,__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december")); from lib import *
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests")
S=json.load(open(H+"/songs.json")); jobs=[]
for n,s in S.items():
    if sys.argv[1:] and not any(n.startswith(a) for a in sys.argv[1:]): continue
    D=f"{C}/{n}"; os.makedirs(D,exist_ok=True); end=max([a+3 for _,a in s["slots"]] or [16.0]) if n[0]=="0" else 60.0 if n[0]=="4" else 16.0
    outs=[dict(file=f"{D}/Kalibre WAV 32.wav",bits=32),dict(file=f"{D}/Kalibre WAV 24.wav",bits=24),dict(file=f"{D}/Kalibre WAV 16.wav",bits=16),dict(file=f"{D}/Kalibre FLAC 24.flac",bits=24,format="flac"),dict(file=f"{D}/Kalibre FLAC 16.flac",bits=16,format="flac"),dict(file=f"{D}/Kalibre MP3 320.mp3",bits=16,format="mp3")]
    if n[0] in "04" : outs=outs[:1]
    if n[0] in "123": outs.append(dict(file=f"{D}/tracks/Kalibre.wav",bits=32,stems=True))
    for o in outs: o["end"]=end
    jobs+=[dict(song=s["file"],rate=s["rate"],params=s["params"],settle=300,save=f"{D}/{n}.kalibre"),dict(song=f"{D}/{n}.kalibre",rate=s["rate"],settle=300,dawproject=f"{D}/{n}.dawproject",out=outs)]
o=run(jobs,quiet=True); open(H+"/export.log","w").write(o); print("\n".join(l for l in o.splitlines() if l.startswith("==") or "NOT" in l or "couldn't" in l or ": 0" in l or "no param" in l)[-6000:])
