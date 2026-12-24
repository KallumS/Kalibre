import os
# bwmarks.py : song 8 in beats with the tempo line as Bitwig writes its own (every point "linear", two at a step), and markers and a time signature
# change (bar 5, 3/4) written in seconds ("marks s") or in beats ("marks b")
import zipfile,re,os,uuid
B=os.path.expanduser("~/Documents/Kalibre Share/Bitwig tests/8 All nine 48/"); z=zipfile.ZipFile(B+"spelled/8 spelled.dawproject"); x=z.read("project.xml").decode()
P=((0,120),(104,120),(104,150),(110,150),(118,90)); ts=re.search(r'<TimeSignature [^>]*?id="([^"]*)"',x).group(1); tid=re.search(r'<Tempo [^>]*?id="([^"]*)"',x).group(1)
x=re.sub(r"<TempoAutomation.*?</TempoAutomation>","",x,flags=re.S)
for u,k in (("seconds",.5),("beats",1)):
    T=f'<Markers timeUnit="{u}" id="mk">'+"".join(f'<Marker time="{b*k:g}" name="Beat {b}"/>' for b in (8,40))+'</Markers>'
    T+='<TempoAutomation timeUnit="beats" unit="bpm" id="tl"><Target parameter="%s"/>'%tid+"".join(f'<RealPoint time="{t}" value="{v}" interpolation="linear"/>' for t,v in P)+'</TempoAutomation>'
    T+=f'<TimeSignatureAutomation timeUnit="{u}" id="tsa"><Target parameter="{ts}"/><TimeSignaturePoint time="0" numerator="4" denominator="4"/><TimeSignaturePoint time="{16*k:g}" numerator="3" denominator="4"/></TimeSignatureAutomation>'
    n="marks "+u[0]; os.makedirs(B+n,exist_ok=True)
    with zipfile.ZipFile(f"{B}{n}/8 {n}.dawproject","w",zipfile.ZIP_DEFLATED) as o:
        for f in z.namelist(): o.writestr(f,x.replace("</Arrangement>",T+"</Arrangement>") if f=="project.xml" else z.read(f))
print("made")
