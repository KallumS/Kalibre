# times2.py: as times.py, but every clip's place in seconds too, with a MIDI part (Neon) across the tempo changes.   times2.py read
import os,sys,zipfile
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); ARG=sys.argv[1:]; sys.argv=[sys.argv[0],"read"]
D0="7 Times in seconds 48"; import re
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),"times.py")).read(); exec(src[:src.index("if sys.argv[1:]!=")])
D=D.replace("6 Times 48",D0)
NOTES=[24+i for i in range(0,28,2)]
if ARG!=["read"]:
    from mend import CID
    neon=next(v for (p,n),v in CID.items() if n=="Neon"); os.makedirs(D+"Cubase from DAWproject",exist_ok=True); z=zipfile.ZipFile(C); S=lambda b:f"{sec(b):.9g}"
    L=lambda b,l:f'time="{S(b)}" duration="{sec(b+l)-sec(b):.9g}"'
    c1=f'<Clip {L(0,4)} name="warped" contentTimeUnit="beats" playStart="1.5"><Clips><Clip time="0" duration="6" contentTimeUnit="beats">{warp}</Clip></Clips></Clip>'
    c2="".join(f'<Clip {L(b,.5)} name="click" contentTimeUnit="seconds" playStart="0">{audio(4,"clicks-48",1)}</Clip>' for b in clicks)
    c3=f'<Clip {L(20,32)} name="notes" contentTimeUnit="beats" playStart="0"><Notes>'+"".join(f'<Note time="{b-20}" duration="0.5" channel="0" key="60" vel="0.8" rel="0.8"/>' for b in NOTES)+'</Notes></Clip>'
    ch=lambda k,d="":f'<Channel audioChannels="2" role="regular" solo="false" id="c{k}" destination="cm">{d}<Pan max="1" min="0" unit="normalized" value="{(0,1)[k==3] if k>1 else .5}" id="p{k}" name="Pan"/><Volume max="2" min="0" unit="linear" value="1" id="v{k}" name="Volume"/></Channel>'
    tr=lambda k,n,t="audio",d="":f'<Track contentType="{t}" loaded="true" id="t{k}" name="{n}" color="#a9afba">{ch(k,d)}</Track>'
    dev=f'<Devices><Vst3Plugin deviceID="{neon}" deviceName="Neon" deviceRole="instrument" loaded="true" id="d1" name="Neon"/></Devices>'
    X=f'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Project version="1.0"><Application name="Kalibre" version="test"/><Transport><Tempo max="666" min="20" unit="bpm" value="120" id="tempo" name="Tempo"/><TimeSignature denominator="4" numerator="4" id="ts"/></Transport>
<Structure>{tr(1,"Warped")}{tr(2,"Clicks")}{tr(3,"Neon","notes",dev)}<Channel audioChannels="2" role="master" id="cm"><Volume max="2" min="0" unit="linear" value="1" id="vm" name="Volume"/></Channel></Structure>
<Arrangement id="arr"><Lanes timeUnit="seconds" id="lanes"><Lanes track="t1"><Clips>{c1}</Clips></Lanes><Lanes track="t2"><Clips>{c2}</Clips></Lanes><Lanes track="t3"><Clips>{c3}</Clips></Lanes></Lanes>
<Markers timeUnit="seconds" id="mk">{"".join(f'<Marker time="{S(b)}" name="Beat {b}"/>' for b in (8,28,40,48))}</Markers>
<TempoAutomation timeUnit="seconds" unit="bpm" id="ta"><Target parameter="tempo"/>{"".join(f'<RealPoint time="{S(b)}" value="{v}" interpolation="hold"/>' for b,v in T)}</TempoAutomation></Arrangement><Scenes/></Project>'''
    __import__("xml.dom.minidom").dom.minidom.parseString(X)
    with zipfile.ZipFile(D+D0+".dawproject","w",zipfile.ZIP_DEFLATED) as o:
        o.writestr("project.xml",X); o.writestr("metadata.xml",z.read("metadata.xml"))
        for f in z.namelist():
            if f.startswith("audio/"): o.writestr(f,z.read(f))
    print("ok",neon)
else:
    import numpy as np,io,contextlib,struct
    src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),"carry.py")).read(); g=dict(__file__=__file__); exec(src[:src.index("K,sr=")],g)
    M,sr=g["read"](D+"Cubase from DAWproject/Mixdown/Cubase WAV 32.wav")
    def on(y,t): i=np.flatnonzero(np.abs(y)>t); return (i[np.r_[True,np.diff(i)>4800]] if i.size else i).tolist()
    print("wanted      ",[round(sec(b)*sr) for b in clicks]); print("clicks, left",on(M[11*sr:,0],.5)[:20] and [x+11*sr for x in on(M[11*sr:,0],.5)]); print("Neon, right ",[x+11*sr for x in on(M[11*sr:,1],.02)])
