import sys,os,subprocess
sys.path.insert(0,"/Users/kal/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/py")
import numpy as np
K="/Users/kal/Documents/Kalibre Share/"; U=K+"Kalibre-git/build/scripts/23-december/audio-uat/"
def save(n,x,sr):
    x=np.clip(np.asarray(x),-1,1).astype(np.float32); x.tofile(f"in/{n}.f32"); open(f"in/{n}.f32.rate","w").write(str(sr))
    subprocess.run(["ffmpeg","-v","error","-y","-f","f32le","-ar",str(sr),"-ac","2","-i",f"in/{n}.f32","-c:a","pcm_s24le",f"in/{n}.f32.wav"],check=True)
def load(f,a=0,d=15):
    sr=int(subprocess.run(["ffprobe","-v","error","-show_entries","stream=sample_rate","-of","csv=p=0",f],capture_output=True,text=True).stdout.split()[0])
    r=subprocess.run(["ffmpeg","-v","error","-ss",str(a),"-t",str(d),"-i",f,"-f","f32le","-ac","2","-"],capture_output=True).stdout
    return np.frombuffer(r,np.float32).reshape(-1,2),sr
S=K+"Studio Pro tests/"
for n,f,a in (("midi48",S+"1 MIDI 48 centre/Kalibre WAV 32.wav",0),("audio48",S+"2 Audio 48 centre/Kalibre WAV 32.wav",0),("both48",S+"3 Both 48 centre/Kalibre WAV 32.wav",0),("both44",S+"3 Both 44 centre/Kalibre WAV 32.wav",0),
  ("music",U+"in/music.wav",0),("song11",U+"songs/11 Song/11 Song - Mix 32.wav",0),("loud9",U+"songs/9 Loud/9 Loud - wav 32.wav",0)):
    x,sr=load(f,a); print(n,sr,len(x)/sr,20*np.log10(np.abs(x).max()+1e-9)); save(n,x,sr)
r=np.random.default_rng(3); sr=44100; n=sr*12; t=np.arange(n)/sr
c=np.zeros((n,2))
for i in range(40):
    p=int((.2+.29*i)*sr); m=min(n-p,4000); e=np.exp(-np.arange(m)/ (sr*.006)); f0=1800+r.uniform(0,1500); pan=r.uniform(.2,.8)
    h=(r.standard_normal(m)*.35+np.sin(2*np.pi*f0*np.arange(m)/sr)+.6*np.sin(2*np.pi*f0*2.3*np.arange(m)/sr))*e*.35; c[p:p+m,0]+=h*pan; c[p:p+m,1]+=h*(1-pan)
save("castanets",c,sr)
h=np.zeros((n,2))
for i in range(48):
    p=int(.25*i*sr); m=min(n-p,int(1.2*sr)); f0=110*2**(r.integers(0,30)/12); pan=r.uniform(.2,.8); s=np.zeros(m); u=np.arange(m)/sr
    for k in range(1,int(17000/f0)): s+=np.sin(2*np.pi*f0*k*u+r.uniform(0,6.28))*np.exp(-u*(2+k*.25))/k**.7
    h[p:p+m,0]+=s*pan*.06; h[p:p+m,1]+=s*(1-pan)*.06
save("harpsichord",h/np.abs(h).max()*.8,sr)
