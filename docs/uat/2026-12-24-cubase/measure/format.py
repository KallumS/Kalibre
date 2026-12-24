# format.py FILE.dawproject… : is it as the format's own rules (github.com/bitwig/dawproject, Project.xsd) say? What Kalibre writes of it only.
import sys,zipfile,xml.etree.ElementTree as ET
N="name color comment".split(); R=N+["id"]; T=R+["timeUnit","track"]; D=R+"deviceID deviceName deviceRole deviceVendor loaded".split()
CONTENT="Lanes Notes Clips Warps Audio Points".split(); DEV="Vst3Plugin ClapPlugin AuPlugin BuiltinDevice".split()
real=(R+"parameterID max min unit value".split(),["unit"],[]); boo=(R+["parameterID","value"],[],[])
# element: attributes allowed, needed, children ("*x": any number, "seq": in this order, else any order)
E={"Project":(["version"],["version"],("seq","Application","Transport","Structure","Arrangement","Scenes")),"Application":(["name","version"],["name","version"],[]),
"Transport":([],[],("seq","Tempo","TimeSignature")),"Tempo":real,"TimeSignature":(R+["parameterID","numerator","denominator"],["numerator","denominator"],[]),
"Structure":([],[],["Track","Channel"]),"Track":(R+["contentType","loaded"],[],("seq","Channel","*Track")),
"Channel":(R+"audioChannels destination role solo".split(),[],("seq","Devices","Mute","Pan","Sends","Volume")),"Devices":([],[],DEV),"Mute":boo,"Pan":real,"Volume":real,"Sends":([],[],["Send"]),
"Send":(R+["destination","type"],[],("seq","Enable","Pan","Volume")),"Enable":boo,"Enabled":boo,"Parameters":([],[],["RealParameter"]),"RealParameter":real,"State":(["path","external"],["path"],[]),
"Arrangement":(R,[],("seq","Lanes","Markers","TempoAutomation","TimeSignatureAutomation")),"Lanes":(T,[],CONTENT),"Clips":(T,[],["Clip"]),"Notes":(T,[],["Note"]),
"Clip":(N+"time duration contentTimeUnit playStart playStop loopStart loopEnd fadeTimeUnit fadeInTime fadeOutTime enable reference".split(),["time"],["1"]+CONTENT),
"Note":("time duration channel key vel rel".split(),"time duration channel key".split(),[]),"Warps":(T+["contentTimeUnit"],["contentTimeUnit"],("seq","Audio","*Warp")),"Warp":(["time","contentTime"],["time","contentTime"],[]),
"Audio":(T+"algorithm channels sampleRate duration".split(),"channels sampleRate duration".split(),("seq","File")),"File":(["path","external"],["path"],[]),
"Target":("parameter expression channel key controller".split(),[],[]),"RealPoint":(["time","value","interpolation"],["time","value"],[]),"BoolPoint":(["time","value"],["time","value"],[]),
"TimeSignaturePoint":(["time","numerator","denominator"],["time","numerator","denominator"],[]),"Markers":(T,[],["Marker"]),"Marker":(N+["time"],["time"],[]),"Scenes":([],[],[])}
P=(T+["unit"],[],("seq","Target","*RealPoint","*BoolPoint","*TimeSignaturePoint"))
for k in("Points","TempoAutomation","TimeSignatureAutomation"): E[k]=P
for D_ in DEV: E[D_]=(D,["deviceName","deviceRole"],("seq","Parameters","Enabled","State"))
E["Transport"]=([],[],("seq","Tempo","TimeSignature"))
INT="channels sampleRate channel key numerator denominator parameterID controller audioChannels".split(); NUM="time duration playStart loopStart loopEnd fadeInTime fadeOutTime contentTime vel rel min max".split()
for f in sys.argv[1:]:
    z=zipfile.ZipFile(f); names=set(z.namelist()); bad=[]
    for part in[n for n in("project.xml","kalibre/project.xml") if n in names]:
        root=ET.fromstring(z.read(part)); ids=[e.get("id") for e in root.iter() if e.get("id")]
        if len(ids)!=len(set(ids)): bad.append("two of one id")
        for e in root.iter():
            if e.tag not in E: bad.append(f"no such element {e.tag}"); continue
            ok,need,kids=E[e.tag]; at=0; once=set()
            bad+=[f"{e.tag}: no attribute {a}" for a in e.attrib if a not in ok]+[f"{e.tag}: needs {a}" for a in need if a not in e.attrib]
            bad+=[f"{e.tag}: {a}={e.get(a)}" for a in INT if a in e.attrib and not e.get(a).lstrip("-").isdigit()]+[f"{e.tag}: {a}={e.get(a)}" for a in NUM if a in e.attrib and not e.get(a).replace(".","",1).lstrip("-").isdigit()]
            bad+=[f"{e.tag}: {a} names nothing" for a in("track","destination","parameter") if a in e.attrib and e.get(a) not in ids]
            bad+=[f"{e.get('path')} isn't in the file" for a in("path",) if a in e.attrib and e.get(a) not in names]
            for c in e:
                if isinstance(kids,tuple):
                    o=[x.lstrip("*") for x in kids[1:]]
                    if c.tag not in o: bad.append(f"{c.tag} in {e.tag}"); continue
                    if o.index(c.tag)<at: bad.append(f"{c.tag} out of order in {e.tag}")
                    at=o.index(c.tag)
                    if "*"+c.tag not in kids and c.tag in once: bad.append(f"two {c.tag} in {e.tag}")
                    once.add(c.tag)
                elif c.tag not in kids: bad.append(f"{c.tag} in {e.tag}")
            if kids and kids[0]=="1" and len(e)>1: bad.append(f"{len(e)} things in a {e.tag}")
    print(f.split("/")[-1],"as the format says" if not bad else sorted(set(bad))[:20],len(names),"parts")
