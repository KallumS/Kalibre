# Test songs as Kalibre's own files, their plug-ins taken from the Mac's list. 120 bpm.
import json,os,re,html
H=__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december"); IN=os.path.join(os.path.dirname(H),"23-december/audio-uat/in/")
PPQ=960
LIST={}
for m in re.finditer(r'<PLUGIN\b[^>]*/?>',open(H+"/home/Support/Plug-ins.xml").read()):
    a={k:html.unescape(v) for k,v in re.findall(r'(\w+)="([^"]*)"',m.group(0))}
    if a.get("format")=="VST3": LIST[a["name"]]=(a,re.sub(r'\s+',' ',m.group(0)))
class Song:
    def __init__(s,name,bpm=120.0): s.name=name; s.id=10; s.tracks=[]; s.tempos=[dict(bpm=float(bpm),rampToNext=False,tick=0)]; s.master=s._t("Master","master",id=1); s.params=[]; s.rate=48000.0
    def nid(s): s.id+=1; return s.id
    def _t(s,name,kind="track",id=None,**k):
        d=dict(id=id or s.nid(),name=name,kind=kind,volumeDb=0.0,pan=0.0,devices=[],sends=[],versions=[dict(id=0,name="",clips=[])],height=40); d.update(k); return d
    def track(s,name,kind="track",**k): t=s._t(name,kind,**k); s.tracks.append(t); return t
    def dev(s,t,name,role="audioFx",**set):
        a,x=LIST[name]; u=int(a["uid"],16); u=u-(1<<32) if u>=1<<31 else u
        d=dict(id=s.nid(),role=role,state="",plugin=dict(format="VST3",identifier=a["file"],name=name,manufacturer=a["manufacturer"],uid=u,isInstrument=a["isInstrument"]=="1",description=x)); t["devices"].append(d)
        for k,v in set.items(): s.params.append(dict(device=d["id"],name=k.replace("_"," "),value=v))
        return d
    def knob(s,d,name,v): s.params.append(dict(device=d["id"],name=name,value=v))
    def audio(s,t,beat,f,secs,start=0.0,sr=48000,ch=1,beats=None,**a):
        au=dict(file=f if "/" in f else IN+f+".wav",sourceStart=start,sourceLength=secs,fileSampleRate=float(sr),fileChannels=ch); au.update(a)
        c=dict(id=s.nid(),kind="audio",name=os.path.basename(f).replace(".wav",""),start=round(beat*PPQ),length=round((beats if beats else secs*s.tempos[0]["bpm"]/60)*PPQ),audio=au); t["versions"][0]["clips"].append(c); return c
    def midi(s,t,beat,beats,notes,name="notes"):
        c=dict(id=s.nid(),kind="midi",name=name,start=round(beat*PPQ),length=round(beats*PPQ),midi=dict(notes=[dict(id=s.nid(),start=round(a*PPQ),length=round(l*PPQ),pitch=p,velocity=v,channel=0) for a,l,p,v in notes])); t["versions"][0]["clips"].append(c); return c
    def save(s):
        d=f"{H}/songs/{s.name}"; os.makedirs(d,exist_ok=True); f=f"{d}/{s.name}.kalibre"
        json.dump(dict(kalibre=1,name=s.name,tempo=dict(tempos=s.tempos,meters=[dict(bar=0,numerator=4,denominator=4)]),tracks=s.tracks,master=s.master,loop=dict(start=0,end=0,on=False),sampleRate=s.rate,nextId=s.id+1,metadata={}),open(f,"w"),indent=1); return f
def run(jobs,name="job",filter="daw compare",quiet=False):
    import subprocess
    p=f"{H}/{name}.json"; json.dump(jobs,open(p,"w"))
    r=subprocess.run([H+"/../../KalibreAppTests_artefacts/Debug/KalibreAppTests",filter],env=dict(os.environ,KALIBRE_FOLDERS=H+"/home",KALIBRE_COMPARE=p),capture_output=True,text=True)
    if not quiet: print(r.stdout[-12000:],r.stderr[-1500:],r.returncode)
    return r.stdout
