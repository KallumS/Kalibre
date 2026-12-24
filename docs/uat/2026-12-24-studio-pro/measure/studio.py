import os
# studio.py [names…] : each centre song's DAWproject and files, from Kalibre as it is now, into "Studio Pro tests" (a second mix too, to see what plays differently each time)
import sys; sys.path.insert(0,os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); from lib import *
R=os.path.expanduser("~")+"/Documents/Kalibre Share/"; C=R+"Cubase tests"; S=R+"Studio Pro tests"
jobs=[]
for k,r in(("48",48000),("44",44100),("96",96000)):
    for t in("1 MIDI","2 Audio","3 Both"):
        n=f"{t} {k} centre"
        if sys.argv[1:] and n not in sys.argv[1:]: continue
        D=f"{S}/{n}"; os.makedirs(D,exist_ok=True); o=lambda f,**a: dict(file=f"{D}/Kalibre {f}",end=16.0,**a)
        outs=[o("WAV 32.wav",bits=32),o("WAV 32 again.wav",bits=32),o("WAV 24.wav",bits=24),o("WAV 16.wav",bits=16),o("FLAC 24.flac",bits=24,format="flac"),o("FLAC 16.flac",bits=16,format="flac")]
        outs+=[o(f"MP3 {b}.mp3",bits=16,format="mp3",kbps=b) for b in(320,192,128)]+[dict(file=f"{D}/tracks/Kalibre.wav",bits=32,stems=True,end=16.0)]
        jobs.append(dict(song=f"{C}/{n}/{n}.kalibre",rate=r,settle=300,dawproject=f"{D}/{n}.dawproject",midi=f"{D}/{n}.mid",out=outs))
o=run(jobs,"studio",quiet=True); open(H+"/studio.log","w").write(o)
print("\n".join(l for l in o.splitlines() if l.startswith("==") or "NOT" in l or "couldn't" in l or "roject" in l or ": 0" in l or "tests" in l)[-6000:])
