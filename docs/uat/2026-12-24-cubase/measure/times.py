# times.py: tempo changes, a time signature change and markers written in seconds, and a trimmed clip that's warped. For Cubase.   times.py read : what its export says
import os,sys,zipfile
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from forms import audio,C
H=os.path.dirname(os.path.abspath(__file__)); D=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/6 Times 48/")
T=[(0,120),(24,150),(36,90),(42,120)]
def sec(b):
    s=0
    for i,(t,v) in enumerate(T):
        e=T[i+1][0] if i+1<len(T) else 1e9
        if b>t: s+=(min(b,e)-t)*60/v
    return s
warp='<Warps contentTimeUnit="seconds" timeUnit="beats">'+audio(4,"drums-48",1,' algorithm="repitch"')+'<Warp time="0" contentTime="0"/><Warp time="6" contentTime="4"/></Warps>'
clicks=[24+i for i in range(0,28,2)]
if sys.argv[1:]!=["read"]:
    os.makedirs(D+"Cubase from DAWproject",exist_ok=True); z=zipfile.ZipFile(C)
    c1=f'<Clip time="0" duration="4" name="warped" contentTimeUnit="beats" playStart="1.5"><Clips><Clip time="0" duration="6" contentTimeUnit="beats">{warp}</Clip></Clips></Clip>'
    c1+=f'<Clip time="8" duration="4" name="warped2" contentTimeUnit="beats" playStart="0">{warp}</Clip>'
    c2="".join(f'<Clip time="{b}" duration="0.5" name="click" contentTimeUnit="seconds" playStart="0">{audio(4,"clicks-48",1)}</Clip>' for b in clicks)
    tr=lambda k,n:f'<Track contentType="audio" loaded="true" id="t{k}" name="{n}" color="#a9afba"><Channel audioChannels="2" role="regular" solo="false" id="c{k}" destination="cm"><Pan max="1" min="0" unit="normalized" value="0.5" id="p{k}" name="Pan"/><Volume max="2" min="0" unit="linear" value="1" id="v{k}" name="Volume"/></Channel></Track>'
    X=f'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Project version="1.0"><Application name="Kalibre" version="test"/><Transport><Tempo max="666" min="20" unit="bpm" value="120" id="tempo" name="Tempo"/><TimeSignature denominator="4" numerator="4" id="ts"/></Transport>
<Structure>{tr(1,"Warped")}{tr(2,"Clicks")}<Channel audioChannels="2" role="master" id="cm"><Volume max="2" min="0" unit="linear" value="1" id="vm" name="Volume"/></Channel></Structure>
<Arrangement id="arr"><Lanes timeUnit="beats" id="lanes"><Lanes track="t1"><Clips>{c1}</Clips></Lanes><Lanes track="t2"><Clips>{c2}</Clips></Lanes></Lanes>
<Markers timeUnit="seconds" id="mk">{"".join(f'<Marker time="{sec(b):.9g}" name="Beat {b}"/>' for b in (8,28,40,48))}</Markers>
<TempoAutomation timeUnit="seconds" unit="bpm" id="ta"><Target parameter="tempo"/>{"".join(f'<RealPoint time="{sec(b):.9g}" value="{v}" interpolation="hold"/>' for b,v in T)}</TempoAutomation>
<TimeSignatureAutomation timeUnit="seconds" id="tsa"><Target parameter="ts"/><TimeSignaturePoint time="0" numerator="4" denominator="4"/><TimeSignaturePoint time="{sec(12):.9g}" numerator="3" denominator="4"/></TimeSignatureAutomation></Arrangement><Scenes/></Project>'''
    __import__("xml.dom.minidom").dom.minidom.parseString(X)
    with zipfile.ZipFile(D+"6 Times 48.dawproject","w",zipfile.ZIP_DEFLATED) as o:
        o.writestr("project.xml",X); o.writestr("metadata.xml",z.read("metadata.xml"))
        for f in z.namelist():
            if f.startswith("audio/"): o.writestr(f,z.read(f))
    print([round(sec(b),3) for b,_ in T], "end",sec(52))
else:
    import numpy as np,runpy,io,contextlib
    with contextlib.redirect_stdout(io.StringIO()): g=runpy.run_path("carry.py")
    M,sr=g["read"](D+"Cubase from DAWproject/Mixdown/Cubase WAV 32.wav"); db,rms=g["db"],g["rms"]
    on=lambda y:(lambda i:(i[np.r_[True,np.diff(i)>2400]] if i.size else i).tolist())(np.flatnonzero(np.abs(y)>.1))
    print("warped, trimmed ",on(M[:2*sr,0]),"\nwarped          ",on(M[4*sr:6*sr,0]))
    got=on(M[12*sr-100:,0]); print("clicks",[(b,round(sec(b)*sr)) for b in clicks],"\nCubase",[x+12*sr-100 for x in got])
