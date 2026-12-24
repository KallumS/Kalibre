# mend.py SONG… : copies of Kalibre's DAWprojects as Cubase can read them, in two steps:
#   "tracks only": a track is marked audio or notes, not both.   "tracks and plug-ins": and each VST3 has its class ID and its settings as a .vstpreset
import math,sys,zipfile,re,struct,json,os
sys.path.insert(0,__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat")); import state as ST
import xml.etree.ElementTree as ET
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests/")
CID={}
for p in ET.parse(os.path.expanduser("~/Library/Preferences/Cubase 15/Cubase Pro VST3 Cache (arm64)/vst3plugins.xml")).getroot():
    for c in p.findall("class"):
        if c.findtext("category")=="Audio Module Class": CID[(p.findtext("path"),c.findtext("name"))]=c.findtext("cid")
def preset(cid,comp,cont):
    body=comp+cont; at=48+len(body); l=[(b"Comp",48,len(comp))]+([(b"Cont",48+len(comp),len(cont))] if cont else [])
    return b"VST3"+struct.pack("<i",1)+cid.encode()+struct.pack("<q",at)+body+b"List"+struct.pack("<i",len(l))+b"".join(k+struct.pack("<qq",o,s) for k,o,s in l)
def parts(raw):
    x=raw[8:].rstrip(b"\0").decode(); g=lambda n:(lambda m:ST.dec(m.group(1)) if m else b"")(re.search(f"<{n}>([^<]*)</{n}>",x)); return g("IComponent"),g("IEditController")
def states(n):
    s=json.load(open(C+f"{n}/{n}.kalibre")); return {(t["name"],i):d for t in s["tracks"]+[s["master"]] for i,d in enumerate(t["devices"])}
def mend(n):
    z=zipfile.ZipFile(C+f"{n}/{n}.dawproject"); x=z.read("project.xml").decode()
    has={}   # what each track's clips are
    for t,b in re.findall(r'<Lanes track="(id\d+)" id="id\d+">\s*<Clips(.*?)</Clips>',x,re.S): has[t]="notes" if "<Notes" in b else "audio"
    def kind(m):
        i=re.search(r' id="(id\d+)"',m.group(0)).group(1); return m.group(0).replace('contentType="audio notes"',f'contentType="{has.get(i,"audio")}"')
    x=re.sub(r'<Track contentType="audio notes"[^>]*>',kind,x)
    def write(name,x,more={}):
        with zipfile.ZipFile(C+f"{n}/{name}.dawproject","w",zipfile.ZIP_DEFLATED) as o:
            o.writestr("project.xml",x); o.writestr("metadata.xml",z.read("metadata.xml"))
            for i in z.namelist():
                if i.startswith("audio/"): o.writestr(i,z.read(i))
            for k,v in more.items(): o.writestr(k,v)
    write(f"{n} - tracks only",x)
    more={}; out=[]; log=[]; S=states(n); track=None; k=0
    for l in x.split("\n"):
        m=re.match(r'\s*<Track .* name="([^"]*)"',l)
        if m: track=m.group(1); k=0
        m=re.match(r'(\s*)<Vst3Plugin deviceID="([^"]*)" deviceName="([^"]*)"',l)
        if m:
            cid=CID[(m.group(2),m.group(3))]; d=S[(track,k)]; k+=1; comp,cont=parts(ST.dec(d["state"])); f=f"plugins/{track}-{k}.vstpreset".replace(" ","_"); more[f]=preset(cid,comp,cont)
            l=l.replace(m.group(2),cid); log.append((track,m.group(3),cid,len(comp),len(cont))); pend=f'{m.group(1)}  <State path="{f}" external="false"/>'
            open_=True
        out.append(l)
        if re.match(r'\s*<Enabled ',l) and track and more and 'pend' in dir() and pend: out.append(pend); pend=None
    write(f"{n} - tracks and plug-ins","\n".join(out),more)
    # and every number to its last digit: a velocity is its 127th, a fader its dB
    X=re.sub(r'(vel|rel)="([0-9.]+)"',lambda m:f'{m.group(1)}="{round(float(m.group(2))*127)/127!r}"',"\n".join(out))
    X=re.sub(r'(<Volume max="2" min="0" unit="linear" value=")([0-9.]+)"',lambda m:f'{m.group(1)}{10**(round(20*math.log10(float(m.group(2))),2)/20)!r}"' if float(m.group(2))>0 else m.group(0),X)
    write(f"{n} - exact",X,more); print(n,has,*log,sep="\n  ")
    os.makedirs(C+f"{n}/presets",exist_ok=True)
    for f,v in more.items(): open(C+f"{n}/presets/"+os.path.basename(f),"wb").write(v)
if __name__=="__main__":
    for n in sys.argv[1:]: mend(n)
