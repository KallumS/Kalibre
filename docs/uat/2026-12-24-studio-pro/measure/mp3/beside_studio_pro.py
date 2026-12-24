# Studio Pro's own MP3s, Kalibre's as it was and as it is, each beside its own program's 32-bit WAV
import sys; src=open("score.py").read().split("def main")[0].replace("os.path.abspath(__file__)","'"+"/private/tmp/claude-501/s/498882769222/scratchpad/mp3/x'"); exec(src); import glob
K="/Users/kal/Documents/Kalibre Share/Studio Pro tests/"
def kb(f): return round(int(subprocess.run(["ffprobe","-v","error","-show_entries","format=bit_rate","-of","csv=p=0",f],capture_output=True,text=True).stdout)/1000)
def job(j):
    song,who,f,ref,k=j; r=dec(ref); 
    if who=="new": r.astype(np.float32).tofile(f"sp-{song[0]}-{k}.f32"); f=f"sp-{song[0]}-{k}.mp3"; subprocess.run(["./enc-new",f"sp-{song[0]}-{k}.f32","48000",str(k),f],check=True)
    return score(r,dec(f),48000)
J=[]
for song in ("1 MIDI 48 centre","2 Audio 48 centre","3 Both 48 centre"):
    ref=K+song+"/Kalibre WAV 32.wav"
    for k in (128,192,320): J+= [(song,"old",f"{K}{song}/Kalibre MP3 {k}.mp3",ref,k),(song,"new","",ref,k)]
    for m in sorted(glob.glob(K+song+"/Studio Pro from DAWproject/Mixdown/*.mp3")): J.append((song,"Studio Pro",m,ref,min((128,192,320),key=lambda x:abs(x-kb(m)))))
with ThreadPoolExecutor(3) as ex: res=list(ex.map(job,J))
print(" "*32+"heard  mean over%  p99  null |   70   1k    5k    8k   12k  15k5   18k  19k5")
for j,r in sorted(zip(J,res),key=lambda x:(x[0][0],x[0][4])): print(f"{j[4]} {j[0]:18s}{j[1]:10s}"+" ".join(f"{v:5.1f}" for v in r[:5])+" | "+" ".join(f"{v:5.2f}" for v in r[5:]))
