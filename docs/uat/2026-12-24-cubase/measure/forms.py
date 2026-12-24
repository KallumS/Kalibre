# forms.py: one DAWproject with the same thing written several ways, to see which of them Cubase reads.   forms.py read : what its export says
import os,sys,json,zipfile,math
D=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/5 Forms 48/"); C=D+"../4 Carry 48/4 Carry 48.dawproject"
N="noise-48"
def audio(dur,f=N,ch=2,al=' algorithm="stretch"',i=[0]): i[0]+=1; return f'<Audio channels="{ch}" duration="{dur}" sampleRate="48000"{al} id="au{i[0]}"><File path="audio/{f}.wav"/></Audio>'
def clip(b,inner,l=4,start=0,unit="seconds",name=N,more=""): return f'<Clip time="{b}" duration="{l}" name="{name}" contentTimeUnit="{unit}" playStart="{start}" fadeTimeUnit="seconds" fadeInTime="0" fadeOutTime="0"{more}>{inner}</Clip>'
nest=lambda a,d=4: f'<Clips><Clip time="0" duration="{d}" contentTimeUnit="seconds">{a}</Clip></Clips>'
warp=lambda dur: f'<Warps contentTimeUnit="seconds" timeUnit="beats">{audio(dur)}<Warp time="0" contentTime="0"/><Warp time="8" contentTime="4"/></Warps>'
pts=lambda ex,unit,v: f'<Points unit="{unit}"><Target expression="{ex}"/><RealPoint time="0" value="{v}" interpolation="hold"/></Points>'
vol=lambda ps: ("vol",ps)
lin=lambda d: 10**(d/20)
rows=[]   # name, what the clip is, volume points
def add(n,f,ps=None,l=4): b=len(rows)*6; rows.append((n,b,f(b),[(b+t,v,i) for t,v,i in ps] if ps else None,l))
add("Plain",lambda b:clip(b,audio(4)))
add("Trim as Kalibre",lambda b:clip(b,audio(2.7),start=.7))
add("Trim full length",lambda b:clip(b,audio(4),start=.7))
add("Trim nested",lambda b:clip(b,nest(audio(4)),start=.7))
add("Trim nested beats",lambda b:clip(b,nest(audio(4),8),start=1.4,unit="beats"))
add("Trim warps",lambda b:clip(b,warp(4),start=1.4,unit="beats"))
add("Trim warps short",lambda b:clip(b,warp(2.7),start=1.4,unit="beats"))
add("Gain points",lambda b:clip(b,f'<Lanes>{audio(4)}{pts("gain","decibel",-6)}</Lanes>'))
add("Gain points linear",lambda b:clip(b,f'<Lanes>{audio(4)}{pts("gain","linear",lin(-6))}</Lanes>'))
add("Transpose points",lambda b:clip(b,f'<Lanes>{audio(4,"sine-440-48",1)}{pts("transpose","semitones",3)}</Lanes>',name="sine-440-48"))
add("Step same time",lambda b:clip(b,audio(4)),[(0,1,"hold"),(2,1,"linear"),(2,lin(-12),"hold")])
add("Step a tick before",lambda b:clip(b,audio(4)),[(0,1,"hold"),(2-1/960,1,"linear"),(2,lin(-12),"hold")])
add("Line in dB",lambda b:clip(b,audio(4)),[(k/8,lin(-20*(k/16 if k<=16 else 2-k/16)),"linear") for k in range(33)])
add("Tempo in beats",lambda b:"".join(clip(b+2+i*2,audio(.4,"clicks-48",1),l=1,name="clicks-48") for i in range(3)),l=8)
T0=rows[-1][1]+2
if sys.argv[0].endswith("forms.py") and sys.argv[1:]!=["read"]:
    os.makedirs(D+"Cubase from DAWproject",exist_ok=True); z=zipfile.ZipFile(C)
    t="";a=""
    for k,(n,b,x,ps,l) in enumerate(rows):
        t+=f'<Track contentType="audio" loaded="true" id="t{k}" name="{n}" color="#a9afba"><Channel audioChannels="2" role="regular" solo="false" id="c{k}" destination="cm"><Mute value="false" id="m{k}" name="Mute"/><Pan max="1" min="0" unit="normalized" value="0.5" id="p{k}" name="Pan"/><Volume max="2" min="0" unit="linear" value="1" id="v{k}" name="Volume"/></Channel></Track>\n'
        P="" if not ps else f'<Points unit="linear"><Target parameter="v{k}"/>'+"".join(f'<RealPoint time="{q:.9g}" value="{v:.9g}" interpolation="{i}"/>' for q,v,i in ps)+"</Points>"
        a+=f'<Lanes track="t{k}"><Clips>{x}</Clips>{P}</Lanes>\n'
    X=f'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Project version="1.0"><Application name="Kalibre" version="test"/><Transport><Tempo max="666" min="20" unit="bpm" value="120" id="tempo" name="Tempo"/><TimeSignature denominator="4" numerator="4" id="ts"/></Transport>
<Structure>{t}<Channel audioChannels="2" role="master" id="cm"><Volume max="2" min="0" unit="linear" value="1" id="vm" name="Volume"/></Channel></Structure>
<Arrangement id="arr"><Lanes timeUnit="beats" id="lanes">{a}</Lanes><TempoAutomation timeUnit="beats" unit="bpm" id="ta"><Target parameter="tempo"/><RealPoint time="0" value="120" interpolation="hold"/><RealPoint time="{T0}" value="150" interpolation="hold"/></TempoAutomation></Arrangement><Scenes/></Project>'''
    __import__("xml.dom.minidom").dom.minidom.parseString(X)
    with zipfile.ZipFile(D+"5 Forms 48.dawproject","w",zipfile.ZIP_DEFLATED) as o:
        o.writestr("project.xml",X); o.writestr("metadata.xml",z.read("metadata.xml"))
        for f in z.namelist():
            if f.startswith("audio/"): o.writestr(f,z.read(f))
    print(z.namelist(),T0,"beats; end at bar",(T0+8)/4+1)
if sys.argv[1:]==["read"] and sys.argv[0].endswith("forms.py"):
    import numpy as np,runpy,io,contextlib
    with contextlib.redirect_stdout(io.StringIO()): g=runpy.run_path("carry.py")
    read,db,rms=g["read"],g["db"],g["rms"]; M,sr=read(D+"Cubase from DAWproject/Mixdown/Cubase WAV 32.wav")
    K=g["K"]; H=os.path.dirname(os.path.abspath(__file__)); n48=K[:4*24000]   # the noise as Kalibre plays it, its first 2 s
    trim=K[9*sr:11*sr]; q=lambda y:" ".join(f"{db(rms(y[i*len(y)//8:(i+1)*len(y)//8])):6.1f}" for i in range(8))
    line=K[12*sr:14*sr]; step=K[15*sr:17*sr]
    for n,b,x,ps,l in rows:
        s=int(b/2*sr); c=M[s:s+2*sr]; w={"Trim":trim,"Line":line,"Step":step,"Gain":n48*lin(-6)}.get(n.split()[0],n48)
        if n.startswith("Transpose"): f=np.abs(np.fft.rfft(c[:sr,0]*np.hanning(sr))); print(f"{n:20} plays {f.argmax()} Hz (523 if moved up three)"); continue
        if n.startswith("Tempo"): y=M[s:s+4*sr,0]; i=np.flatnonzero(np.abs(y)>.1); print(f"{n:20} clicks at",i[np.r_[True,np.diff(i)>2400]].tolist(),"(48000 86400 124800 if right)"); continue
        print(f"{n:20} {q(c)}   left {db(np.abs(c-w).max()):7.1f} / {db(rms(c-w)):7.1f}")
