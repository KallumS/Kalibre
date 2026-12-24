# songs.py : every test song, as Kalibre's own files; songs.json says what's in them
import sys; sys.path.insert(0,__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december")); from lib import *
F=lambda n,k: f"{H}/in/{n}-{k}.wav"
def bassline(): return [(b*4+x,l,p,v) for b,r in enumerate([36,33,41,43,36,33,41]) for x,l,p,v in[(0,.75,r,110),(1,.5,r,90),(1.5,.5,r+12,70),(2.5,1,r,100),(3.5,.25,r+7,60)]]
def pads(): return [(b*4,3.75,n,75+i*8) for b,c in enumerate([(60,64,67),(57,60,64),(53,57,60),(55,59,62),(60,64,67),(57,60,64),(53,57,60)]) for i,n in enumerate(c)]
def keys(): return [(b*4+i*.5,.45,[72,76,79,84,79,76,74,71][i]-(3 if b%2 else 0),50+i*9) for b in range(7) for i in range(8)]
def pluck(): return [(b*2+i/3,.3,[64,67,71][i]+(b%3)*2,60+(b*7+i*13)%60) for b in range(14) for i in range(3)]
def beat(): return [(b*2+x,.2,p,v) for b in range(14) for x,p,v in[(0,36,115),(1,38,100),(0,42,70),(.5,42,55),(1,42,75),(1.5,46,60)]]
def pan0(k,sr):
    s=Song(f"0 Pan and faders {k}"); s.rate=sr; b=0; s.slots=[]
    for f,ch in(("level-18",1),("noise",2)):
        for p in(-1,-.75,-.5,-.25,0,.25,.5,.75,1): t=s.track(f"Pan {p:+} {'mono' if ch==1 else 'stereo'}",pan=float(p)); s.audio(t,b,F(f,k),1.0,ch=ch,sr=sr); s.slots.append((t["name"],b/2)); b+=3
    for g in(-24,-12,-6,-3,3,6): t=s.track(f"Fader {g:+}",volumeDb=float(g)); s.audio(t,b,F("level-18",k),1.0,sr=sr); s.slots.append((t["name"],b/2)); b+=3
    return s
def midi(k,sr,P):
    s=Song(f"1 MIDI {k}{'' if P else ' centre'}"); s.rate=sr
    t=s.track("Bass",volumeDb=-8.0); d=s.dev(t,"Serum 2","instrument"); s.knob(d,"A Rand Phase",0.0); d=s.dev(t,"kHs Distortion"); s.knob(d,"Drive",.55); d=s.dev(t,"kHs 3-Band EQ"); s.knob(d,"Low",.6); s.knob(d,"High",.35); s.midi(t,0,28,bassline())
    t=s.track("Pad",volumeDb=-14.0,pan=-.5*P); s.dev(t,"CS40","instrument"); d=s.dev(t,"kHs Chorus"); s.knob(d,"Mix",.5); d=s.dev(t,"kHs Reverb"); s.knob(d,"Mix",.4); s.midi(t,0,28,pads())
    t=s.track("Keys",volumeDb=-11.0,pan=.3*P); s.dev(t,"Neon","instrument"); d=s.dev(t,"kHs Delay"); s.knob(d,"Feedback",.35); s.knob(d,"Mix",.3); s.midi(t,0,28,keys())
    t=s.track("Pluck",volumeDb=-9.0,pan=1.0*P); s.dev(t,"VB-1","instrument"); d=s.dev(t,"kHs Compressor"); s.knob(d,"Threshold",.6); s.midi(t,0,28,pluck())
    t=s.track("Beat",volumeDb=-10.0,pan=-.25*P); s.dev(t,"LM-7","instrument"); d=s.dev(t,"kHs Transient Shaper"); s.knob(d,"Attack",.65); s.midi(t,0,28,beat())
    return s
def audio(k,sr,P):
    s=Song(f"2 Audio {k}{'' if P else ' centre'}"); s.rate=sr
    t=s.track("Drums",volumeDb=-6.0); d=s.dev(t,"kHs Transient Shaper"); s.knob(d,"Attack",.7); d=s.dev(t,"kHs Limiter"); s.knob(d,"Threshold",.6)
    for b in(0,8,16,24): s.audio(t,b,F("drums",k),4.0 if b<24 else 2.0,sr=sr)
    t=s.track("Voice",volumeDb=-9.0,pan=.25*P); d=s.dev(t,"kHs 3-Band EQ"); s.knob(d,"Low",.3); s.knob(d,"High",.65); d=s.dev(t,"kHs Reverb"); s.knob(d,"Mix",.35)
    for b in(4,16): s.audio(t,b,F("voice",k),4.0,sr=sr)
    t=s.track("Music",volumeDb=-12.0,pan=-.5*P); d=s.dev(t,"kHs Compressor"); s.knob(d,"Threshold",.55); s.audio(t,0,F("music",k),14.0,sr=sr,ch=2)
    t=s.track("Tone",volumeDb=-18.0,pan=-1.0*P); s.audio(t,8,F("sine-440",k),4.0,sr=sr)
    return s
def both(k,sr,P):
    s=Song(f"3 Both {k}{'' if P else ' centre'}"); s.rate=sr
    r=s.track("Echo","return",volumeDb=-3.0); d=s.dev(r,"kHs Delay"); s.knob(d,"Mix",1.0); s.knob(d,"Feedback",.4)
    t=s.track("Bass",volumeDb=-9.0); d=s.dev(t,"Serum 2","instrument"); s.knob(d,"A Rand Phase",0.0); d=s.dev(t,"kHs Compressor"); s.knob(d,"Threshold",.6); s.midi(t,0,28,bassline())
    t=s.track("Keys",volumeDb=-12.0,pan=.4*P,sends=[dict(target=r["id"],gainDb=-6.0,preFader=False)]); s.dev(t,"Neon","instrument"); d=s.dev(t,"kHs 3-Band EQ"); s.knob(d,"Low",.35); s.midi(t,0,28,keys())
    t=s.track("Drums",volumeDb=-7.0); d=s.dev(t,"kHs Distortion"); s.knob(d,"Drive",.52)
    for b in(0,8,16,24): s.audio(t,b,F("drums",k),4.0 if b<24 else 2.0,sr=sr)
    t=s.track("Voice",volumeDb=-10.0,pan=-.35*P,sends=[dict(target=r["id"],gainDb=-9.0,preFader=False)]); d=s.dev(t,"kHs Reverb"); s.knob(d,"Mix",.3)
    for b in(4,16): s.audio(t,b,F("voice",k),4.0,sr=sr)
    return s
def carry(k,sr):
    s=Song(f"4 Carry {k}"); s.rate=sr; s.slots=[]; at=[0]
    def slot(n,l=4,gap=2): b=at[0]; at[0]+=l+gap; s.slots.append((n,b,l)); return b
    V=lambda db:(db+60)/66
    lane=lambda kind,pts,**k:[dict(id=s.nid(),target=dict(kind=kind,**k),points=[dict(tick=round(b*PPQ),value=v,curve=c,step=st) for b,v,c,st in pts],shown=False)]
    one=lambda n,**k:s.track(n,**k)
    b=slot("Plain"); s.audio(one("Plain"),b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Clip gain -6"); s.audio(one("Clip gain -6"),b,F("noise",k),2.0,sr=sr,ch=2,gainDb=-6.0)
    b=slot("Fades"); s.audio(one("Fades"),b,F("noise",k),2.0,sr=sr,ch=2,fadeIn=.5,fadeOut=.5)
    b=slot("Trimmed"); s.audio(one("Trimmed"),b,F("noise",k),2.0,start=.7,sr=sr,ch=2)
    b=slot("Volume line"); t=one("Volume line"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("volume",[(b,V(0),0,False),(b+2,V(-20),0,False),(b+4,V(0),0,False)])
    b=slot("Volume step"); t=one("Volume step"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("volume",[(b,V(0),0,True),(b+2,V(-12),0,True)])
    b=slot("Mute line"); t=one("Mute line"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("mute",[(b,0,0,True),(b+2,1,0,True),(b+3,0,0,True)])
    b=slot("Polarity"); s.audio(one("Polarity",phaseInvert=True),b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Reversed"); s.audio(one("Reversed"),b,F("drums",k),2.0,sr=sr,reversed=True)
    b=slot("Transposed"); s.audio(one("Transposed"),b,F("sine-440",k),2.0,sr=sr,transpose=3.0,warp="spectral",sourceBpm=120.0)
    b=slot("Warped"); s.audio(one("Warped"),b,F("drums",k),4.0,sr=sr,beats=6,warp="repitch",sourceBpm=90.0)
    b=slot("Track delay"); s.audio(one("Track delay",delayMs=10.0),b,F("clicks",k),2.0,sr=sr)
    fo=s.track("Folder -6","folder",volumeDb=-6.0); b=slot("In a folder -6"); s.audio(one("In a folder -6",parent=fo["id"]),b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Off"); t=one("Off"); d=s.dev(t,"kHs Distortion"); d["bypassed"]=True; s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Knob line"); t=one("Knob line"); d=s.dev(t,"kHs 3-Band EQ"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("param",[(b,.5,0,False),(b+4,0.0,0,False)],device=d["id"],param=1,paramName="Mid")
    b=slot("Tempo change",8); s.tempos+=[dict(bpm=150.0,rampToNext=False,tick=(b+2)*PPQ)]; t=one("After the tempo change")
    for i in range(3): s.audio(t,b+2+i*2,F("clicks",k),.4,sr=sr,beats=1)
    return s
def nine(k,sr):   # everything the nine faults touched, once they were mended: straight from Kalibre's own DAWproject
    s=Song(f"8 All nine {k}"); s.rate=sr; s.slots=[]; at=[0]
    def slot(n,l=4,gap=2): b=at[0]; at[0]+=l+gap; s.slots.append((n,b,l)); return b
    V=lambda db:(db+60)/66
    lane=lambda kind,pts,**k:[dict(id=s.nid(),target=dict(kind=kind,**k),points=[dict(tick=round(b*PPQ),value=v,curve=c,step=st) for b,v,c,st in pts],shown=False)]
    one=lambda n,**k:s.track(n,**k)
    s.master["volumeDb"]=-6.0; d=s.dev(s.master,"kHs 3-Band EQ"); s.knob(d,"Low",.6)
    b=slot("Plain"); s.audio(one("Plain"),b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Clip gain -6"); s.audio(one("Clip gain -6"),b,F("noise",k),2.0,sr=sr,ch=2,gainDb=-6.0)
    b=slot("Trimmed"); s.audio(one("Trimmed"),b,F("noise",k),2.0,start=.7,sr=sr,ch=2)
    b=slot("Volume line"); t=one("Volume line"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("volume",[(b,V(0),0,False),(b+2,V(-20),0,False),(b+4,V(0),0,False)])
    b=slot("Volume step"); t=one("Volume step"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("volume",[(b,V(0),0,True),(b+2,V(-12),0,True)])
    b=slot("Reversed"); s.audio(one("Reversed"),b,F("drums",k),2.0,sr=sr,reversed=True)
    b=slot("Track delay"); s.audio(one("Track delay",delayMs=10.0),b,F("clicks",k),2.0,sr=sr)
    b=slot("Track early"); s.audio(one("Track early",delayMs=-25.0),b,F("clicks",k),2.0,sr=sr)
    b=slot("Warped, trimmed"); s.audio(one("Warped, trimmed"),b,F("drums",k),4.0,sr=sr,beats=4,warp="repitch",sourceBpm=90.0)["offset"]=1440
    b=slot("Warped loop"); s.audio(one("Warped loop"),b,F("drums",k),4.0,sr=sr,beats=4,warp="repitch",sourceBpm=90.0)["loopLength"]=960
    b=slot("Plain loop"); s.audio(one("Plain loop"),b,F("clicks",k),2.0,sr=sr)["loopLength"]=1200
    b=slot("Notes, looped"); t=one("Notes, looped"); s.dev(t,"LM-7","instrument"); s.midi(t,b,4,[(0,.2,36,100),(.5,.2,42,90)])["loopLength"]=960
    b=slot("Knob line"); t=one("Knob line"); d=s.dev(t,"kHs 3-Band EQ"); s.audio(t,b,F("noise",k),2.0,sr=sr,ch=2); t["automation"]=lane("param",[(b,.5,0,False),(b+4,0.0,0,False)],device=d["id"],param=1,paramName="Mid")
    b=slot("Notes, trimmed"); t=one("Notes, trimmed"); s.dev(t,"LM-7","instrument"); s.midi(t,b,4,[(i/2,.2,36 if i%2 else 42,100) for i in range(12)])["offset"]=1440
    b=slot("Warped, bent"); s.audio(one("Warped, bent"),b,F("drums",k),4.0,sr=sr,beats=4,warp="repitch",sourceBpm=120.0)["audio"]["markers"]=[dict(sourceSeconds=x,tick=round(y*PPQ)) for x,y in((0,0),(.5,1.5),(1,2),(2,4))]
    b=slot("Master line"); s.audio(one("Master line"),b,F("noise",k),2.0,sr=sr,ch=2); s.master["automation"]=lane("volume",[(b-1,V(-6),0,True),(b+1,V(-6),0,False),(b+3,V(-26),0,False),(b+4.5,V(-6),0,True)])
    fo=s.track("Folder, EQ","folder",volumeDb=-3.0); d=s.dev(fo,"kHs 3-Band EQ"); s.knob(d,"High",.7); b=slot("In a folder, EQ"); s.audio(one("In a folder, EQ",parent=fo["id"]),b,F("noise",k),2.0,sr=sr,ch=2)
    b=slot("Tempo changes",24); s.tempos+=[dict(bpm=150.0,rampToNext=False,tick=(b+2)*PPQ),dict(bpm=150.0,rampToNext=True,tick=(b+8)*PPQ),dict(bpm=90.0,rampToNext=False,tick=(b+16)*PPQ)]; s.b=b
    t=one("Clicks through it")
    for i in range(0,24,2): s.audio(t,b+i,F("clicks",k),.3,sr=sr,beats=.5)
    t=one("Notes through it",volumeDb=-60.0); s.dev(t,"LM-7","instrument"); s.midi(t,b,24,[(i+.5,.2,36,100) for i in range(24)])
    t=one("Every strength",volumeDb=-60.0); s.midi(t,0,64,[(i/2,.4,60,i+1) for i in range(127)])
    s.markers=[dict(id=s.nid(),tick=(b+q)*PPQ,name=f"Beat {q}") for q in(4,12,20)]
    return s
if __name__=="__main__":
    out={}
    for k,sr in((48,48000.0),(44,44100.0),(96,96000.0)):
        for s in [pan0(k,sr)]+[f(k,sr,P) for f in(midi,audio,both) for P in(1,0)]+([carry(k,sr),nine(k,sr)] if k==48 else []): out[s.name]=dict(file=s.save(),params=s.params,rate=sr,slots=getattr(s,"slots",[]))
    json.dump(out,open(H+"/songs.json","w"),indent=1); print(len(out),"songs")
