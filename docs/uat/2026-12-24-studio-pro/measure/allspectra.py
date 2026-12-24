# Every song's mix from Kalibre beside Cubase's and Bitwig's: python3 allspectra.py <spectrum program> <folder with "Cubase tests" and "Bitwig tests">
import subprocess,sys,os,glob
from concurrent.futures import ThreadPoolExecutor
prog,root=sys.argv[1:3]; jobs=[]
for song in("1 MIDI","2 Audio","3 Both"):
    for k in("48","44","96"):
        n=f"{song} {k} centre"
        for daw,ways in(("Cubase",{"DAWproject":"Cubase from DAWproject/Mixdown/Cubase WAV 32.wav","by hand":"Cubase built by hand/Mixdown/Cubase WAV 32.wav"}),
                        ("Bitwig",{"DAWproject":"dp/a/Master.wav|dp/a/* Master.wav","by hand":"hand/a/Master.wav|hand/a/* Master.wav"})):
            for way,at in ways.items():
                d=f"{root}/{daw} tests/{n}"; k32=f"{d}/Kalibre WAV 32.wav"
                hit=[g for p in at.split("|") for g in glob.glob(glob.escape(d)+"/"+p)]
                if hit and os.path.exists(k32): jobs.append((f"{n}, {daw} {way}",k32,hit[0]))
                else: print("none:",n,daw,way)
with ThreadPoolExecutor(2) as e:
    for j,o in zip(jobs,e.map(lambda j: subprocess.run([prog,*j],capture_output=True,text=True).stdout,jobs)):
        L=o.strip().split("\n"); print(f"{j[0]:36}",L[1].strip() if len(L)>1 else o,"|",L[-1].strip())
        open("/private/tmp/claude-501/s/498882769222/scratchpad/spectra.txt","a").write(o)
