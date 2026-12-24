# Kalibre's mixes beside Studio Pro's, in third-octave bands: python3 stspectra.py <spectrum program> <"Studio Pro tests" folder> <scratch folder>
import subprocess,sys,os
from concurrent.futures import ThreadPoolExecutor
prog,root,tmp=sys.argv[1:4]; jobs=[]
def wav(p):   # FLAC and MP3 read through the Mac's own reader
    if p.endswith(".wav"): return p
    o=os.path.join(tmp,p.replace("/","_")+".wav")
    subprocess.run(["afconvert","-f","WAVE","-d","LEF32",p,o],check=True); return o
for song in("1 MIDI","2 Audio","3 Both"):
    for k in("44","48","96"):
        d=f"{root}/{song} {k} centre"
        for way in("from DAWproject","built by hand"):
            s=f"{d}/Studio Pro {way}/Mixdown/Studio A"
            if not os.path.exists(s+".wav"): continue
            for kal,ext in(("WAV 32.wav","wav"),("FLAC 24.flac","flac"),("MP3 320.mp3","mp3")):
                a=f"{d}/Kalibre {kal}"
                if os.path.exists(a): jobs.append((f"{song} {k}, {way}, {ext}",a,f"{s}.{ext}"))
    if song=="3 Both":
        for l,ks in(("B",("WAV 24.wav","FLAC 16.flac","MP3 192.mp3")),("C",("WAV 16.wav","MP3 128.mp3"))):
            for kal in ks: jobs.append((f"3 Both 48, {kal}",f"{root}/3 Both 48 centre/Kalibre {kal}",f"{root}/3 Both 48 centre/Studio Pro from DAWproject/Mixdown/Studio {l}.{kal[-4:].strip('.')}"))
def run(j): return subprocess.run([prog,j[0],wav(j[1]),wav(j[2])],capture_output=True,text=True)
with ThreadPoolExecutor(4) as e:
    for j,r in zip(jobs,e.map(run,jobs)):
        L=r.stdout.strip().split("\n"); print(f"{j[0]:36}",L[1].strip() if len(L)>1 else r.stderr,"|",L[-1].strip())
        open(tmp+"/spectra-studio.txt","a").write(r.stdout)
