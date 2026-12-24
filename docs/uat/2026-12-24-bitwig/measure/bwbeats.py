import os
# bwbeats.py : song 8 for Bitwig, everything in beats: "plain" (Kalibre's own copy in the file, tempo changes moved to beats) and
# "spelled" (written by Kalibre with one tempo, so in beats, and the tempo changes put in)
import sys; sys.path.insert(0,os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); from lib import *
import zipfile,uuid,hashlib
C=os.path.expanduser("~")+"/Documents/Kalibre Share/Cubase tests/8 All nine 48/8 All nine 48.kalibre"; B=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests/8 All nine 48/"
s=json.load(open(C)); b=[t["tick"]/PPQ for t in s["tempo"]["tempos"]]; print(b,[t["bpm"] for t in s["tempo"]["tempos"]])
s["tempo"]["tempos"]=s["tempo"]["tempos"][:1]; os.makedirs(H+"/songs/8 one tempo",exist_ok=True); one=H+"/songs/8 one tempo/8 one tempo.kalibre"; json.dump(s,open(one,"w"))
run([dict(song=one,rate=48000,settle=300,dawproject=B+"one tempo.dawproject")],"onetempo",quiet=True)
T='<TempoAutomation timeUnit="beats" unit="bpm" id="tempoLine"><Target parameter="%s"/>'+"".join(f'<RealPoint time="{t:g}" value="{v}" interpolation="{i}"/>' for t,v,i in((0,120,"hold"),(b[1],150,"hold"),(b[2],150,"linear"),(b[3],90,"hold")))+'</TempoAutomation>'
def make(src,name,x):
    z=zipfile.ZipFile(src); tid=re.search(r'<Tempo [^>]*?id="([^"]*)"',x).group(1); x=re.sub(r"\s*<TempoAutomation.*?</TempoAutomation>","",x,flags=re.S); x=x.replace("</Arrangement>",T%tid+"</Arrangement>")
    os.makedirs(B+name,exist_ok=True)
    with zipfile.ZipFile(f"{B}{name}/8 {name}.dawproject","w",zipfile.ZIP_DEFLATED) as o:
        for n in z.namelist():
            if n=="project.xml" or n.startswith("kalibre/"): continue
            d=z.read(n)
            if n.startswith("plugins/"): m="plugins/"+str(uuid.uuid5(uuid.NAMESPACE_URL,n+hashlib.sha256(d).hexdigest()))+".vstpreset"; assert f'"{n}"' in x,n; x=x.replace(f'"{n}"',f'"{m}"'); n=m
            o.writestr(n,d)
        o.writestr("project.xml",x)
    print(name,x.count("<Clip "),re.findall(r'<Lanes timeUnit="[^"]*"',x),len(re.findall('timeUnit="seconds"',x)))
f=B+"8 All nine 48.dawproject"; make(f,"plain",zipfile.ZipFile(f).read("kalibre/project.xml").decode())
f=B+"one tempo.dawproject"; make(f,"spelled",zipfile.ZipFile(f).read("project.xml").decode())
