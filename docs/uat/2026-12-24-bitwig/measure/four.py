# four.py [names…] : each song from Kalibre as it is now, its DAWproject for Bitwig (into "Bitwig tests") and for Cubase (into "Cubase tests"), and Kalibre's own mix
import sys; sys.path.insert(0,"/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); from lib import *
C="/Users/kal/Documents/Kalibre Share/Cubase tests"; B="/Users/kal/Documents/Kalibre Share/Bitwig tests"
jobs=[]
for n in sys.argv[1:]:
    src=f"{C}/{n}/{n}.kalibre"
    if not os.path.exists(src): src=f"{H}/songs/{n}/{n}.kalibre"
    for d in (f"{B}/{n}/mended",f"{C}/{n}/mended"): os.makedirs(d,exist_ok=True)
    jobs.append(dict(song=src,rate=48000,settle=300,dawproject=f"{B}/{n}/mended/{n} new.dawproject",dawprojectCubase=f"{C}/{n}/mended/{n} new.dawproject",out=[dict(file=f"{B}/{n}/mended/Kalibre WAV 32.wav",bits=32,end=66.0 if n[0] in "89" else 16.0)]))
o=run(jobs,"four",quiet=True); print("\n".join(l for l in o.splitlines() if l.startswith("==") or "NOT" in l or "couldn't" in l or "roject" in l or "tests" in l)[-6000:])
