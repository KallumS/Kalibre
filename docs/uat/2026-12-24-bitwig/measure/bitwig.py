import os
# bitwig.py [names…] : each centre song's DAWproject and files, from Kalibre as it is now, into "Bitwig tests"
import sys; sys.path.insert(0,os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); from lib import *
C=os.path.expanduser("~")+"/Documents/Kalibre Share/Cubase tests"; B=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests"
names=[f"{n} {k} centre" for k in(48,44,96) for n in("1 MIDI","2 Audio","3 Both")]+["8 All nine 48"]+[f"0 Pan and faders {k}" for k in(48,)]
jobs=[]
for n in names:
    if sys.argv[1:] and not any(n.startswith(a) for a in sys.argv[1:]): continue
    D=f"{B}/{n}"; os.makedirs(D,exist_ok=True); r={"48":48000,"44":44100,"96":96000}[re.search(r" (48|44|96)( |$)",n).group(1)]
    end={"0":75.0,"8":66.0}.get(n[0],16.0)
    outs=[dict(file=f"{D}/Kalibre WAV 32.wav",bits=32,end=end)]
    if n[0] in "123":
        outs+=[dict(file=f"{D}/Kalibre WAV 24.wav",bits=24,end=end),dict(file=f"{D}/Kalibre WAV 16.wav",bits=16,end=end),dict(file=f"{D}/Kalibre FLAC 24.flac",bits=24,format="flac",end=end),dict(file=f"{D}/Kalibre FLAC 16.flac",bits=16,format="flac",end=end),dict(file=f"{D}/Kalibre MP3 320.mp3",bits=16,format="mp3",end=end),dict(file=f"{D}/tracks/Kalibre.wav",bits=32,stems=True,end=end)]
    src=f"{C}/{n}/{n}.kalibre"
    if not os.path.exists(src): src=f"{H}/songs/{n}/{n}.kalibre"
    jobs.append(dict(song=src,rate=r,settle=300,dawproject=f"{D}/{n}.dawproject",out=outs))
o=run(jobs,"bitwig",quiet=True); open(H+"/bitwig.log","w").write(o); print("\n".join(l for l in o.splitlines() if l.startswith("==") or "NOT" in l or "couldn't" in l or "carry" in l or "tests passed" in l)[-6000:])
