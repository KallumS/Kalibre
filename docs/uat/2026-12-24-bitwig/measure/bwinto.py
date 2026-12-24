# bwinto.py make | read FILE : how Bitwig takes a clip's place in its file, written every way, at 120 and at 150
import sys,os,zipfile
B=os.path.expanduser("~/Documents/Kalibre Share/Bitwig tests/9 Four mends 48/into/"); os.makedirs(B,exist_ok=True)
N=B+"noise-48.wav"
V=["outer seconds","outer seconds, inner stop","inner","inner, stop","inner, outer unit","inner, stop, outer unit","not nested","warps"]
if sys.argv[1]=="make":
    x='<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n<Project version="1.0"><Application name="Kalibre" version="0"/><Transport><Tempo max="666" min="20" unit="bpm" value="100" id="t"/><TimeSignature denominator="4" numerator="4" id="m"/></Transport><Structure><Track contentType="audio" loaded="true" id="k" name="Into"><Channel audioChannels="2" destination="mm" role="regular" id="c"><Volume max="2" min="0" unit="linear" value="1" id="v"/></Channel></Track><Channel audioChannels="2" role="master" id="mm" name="Master"><Volume max="2" min="0" unit="linear" value="1" id="mv"/></Channel></Structure><Arrangement id="a"><Lanes timeUnit="beats" id="l"><Lanes track="k" id="l2"><Clips id="cl">'
    n=0
    for j,bpm in enumerate((100,150)):
        for v in V:
            at=j*48+(n%8)*4; stop=' playStop="4.0"' if "stop" in v else ""; F='<File path="audio/noise-48.wav"/></Audio>'; A=f'<Audio channels="2" duration="4" sampleRate="48000" algorithm="raw" id="w{n}">'+F; g=4*bpm/60
            h=f'<Clip time="{at}" duration="2" name="v{n}" fadeTimeUnit="beats" fadeInTime="0" fadeOutTime="0"'
            if v.startswith("outer"): x+=h+f' contentTimeUnit="seconds" playStart="0.7"><Clips id="q{n}"><Clip time="0" duration="4" contentTimeUnit="seconds"'+(' playStart="0"'+stop if stop else "")+f'>{A}</Clip></Clips></Clip>'
            elif v.startswith("inner"): x+=h+(' contentTimeUnit="beats"' if "unit" in v else "")+f' playStart="0"><Clips id="q{n}"><Clip time="0" duration="{g}" contentTimeUnit="seconds" playStart="0.7"{stop}>{A}</Clip></Clips></Clip>'
            elif v=="not nested": x+=h+f' contentTimeUnit="seconds" playStart="0.7">{A}</Clip>'
            else: x+=h+f' contentTimeUnit="beats" playStart="{.7*bpm/60}"><Clips id="q{n}"><Clip time="0" duration="{g}" contentTimeUnit="beats"><Warps contentTimeUnit="seconds" timeUnit="beats" id="z{n}">{A}<Warp time="0" contentTime="0"/><Warp time="{g}" contentTime="4"/></Warps></Clip></Clips></Clip>'
            n+=1
    x+='</Clips></Lanes></Lanes><TempoAutomation timeUnit="beats" unit="bpm" id="ta"><Target parameter="t"/><RealPoint time="0" value="100" interpolation="linear"/><RealPoint time="48" value="100" interpolation="linear"/><RealPoint time="48" value="150" interpolation="linear"/></TempoAutomation></Arrangement><Scenes/></Project>'
    with zipfile.ZipFile(B+"into 3.dawproject","w") as z: z.writestr("project.xml",x); z.writestr("metadata.xml",'<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n<MetaData><Title>into</Title></MetaData>'); z.write(N,"audio/noise-48.wav")
else:
    sys.path.insert(0,os.path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat"))
    import numpy as np,struct
    def read(p):
        b=open(p,"rb").read(); i=12
        while i<len(b):
            k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
            if k==b"fmt ": f,c,_,_,_,bits=struct.unpack("<HHIIHH",b[i+8:i+24])
            if k==b"data":
                d=b[i+8:i+8+n]
                if bits==32: y=np.frombuffer(d,"<f4").astype(float)
                elif bits==16: y=np.frombuffer(d,"<i2")/32768
                else: q=np.frombuffer(d,np.uint8).reshape(-1,3).astype(np.int64); y=((q[:,0]|q[:,1]<<8|q[:,2]<<16)^0x800000)-0x800000
                return y.reshape(-1,c)[:,0]
            i+=8+n+(n&1)
    S,X=read(N),read(sys.argv[2])
    for j,bpm in enumerate((100,150)):
        for n,v in enumerate(V):
            at=(n*4*.6 if j==0 else 48*.6+n*4*.4)+.1; s=round(at*48000); y=X[s:s+8192]
            L=1<<18; c=np.fft.irfft(np.fft.rfft(S,L)*np.conj(np.fft.rfft(y,L)),L); print(f"{bpm} {v:28} began at {np.argmax(np.abs(c))/48000-.1:.4f} s (0.7 wanted)")
