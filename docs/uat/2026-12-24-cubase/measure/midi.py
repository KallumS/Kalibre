# midi.py : Kalibre's own MIDI export of the two songs with notes, read back and checked against what was written into them
import sys; sys.path.insert(0,__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december")); from lib import *
import songs as SG
C=__import__("os").path.expanduser("~/Documents/Kalibre Share/Cubase tests"); N=["1 MIDI 48 centre","3 Both 48 centre"]
o=run([dict(song=f"{C}/{n}/{n}.kalibre",rate=48000,settle=300,midi=f"{C}/{n}/Kalibre MIDI.mid",out=[]) for n in N],quiet=True); print("\n".join(l for l in o.splitlines() if "midi" in l or "==" in l))
def read(f):
    b=open(f,"rb").read(); p=14; ppq=int.from_bytes(b[12:14],"big"); T=[]
    while p<len(b):
        n=int.from_bytes(b[p+4:p+8],"big"); d=b[p+8:p+8+n]; p+=8+n; i=t=st=0; on={}; name=""; out=[]
        def v():
            nonlocal i; x=0
            while 1:
                c=d[i]; i+=1; x=x<<7|c&127
                if c<128: return x
        while i<len(d):
            t+=v()
            if d[i]&128: st=d[i]; i+=1
            if st==255:
                k=d[i]; i+=1; l=v()
                if k==3: name=d[i:i+l].decode()
                i+=l
            elif st in(240,247): i+=v()
            else:
                a=d[i]; i+=1; w=0
                if st>>4 not in(12,13): w=d[i]; i+=1
                if st>>4==9 and w: on.setdefault(a,[]).append((t,w))
                elif st>>4 in(8,9) and on.get(a): s,w0=on[a].pop(0); out.append((round(s/ppq,4),round((t-s)/ppq,4),a,w0))
        T.append((name,sorted(out)))
    return ppq,T
W=dict(Bass=SG.bassline,Pad=SG.pads,Keys=SG.keys,Pluck=SG.pluck,Beat=SG.beat)
for n in N:
    ppq,T=read(f"{C}/{n}/Kalibre MIDI.mid"); print(n,"ppq",ppq)
    for name,x in T:
        w=sorted((float(a),float(l),p,v) for a,l,p,v in W[name]()) if name in W else []
        print("  ",repr(name),len(x),"notes; asked for",len(w),"; furthest off (beats)",max([max(abs(a[0]-b[0]),abs(a[1]-b[1])) for a,b in zip(x,w)] or [0]),"pitches and strengths the same",[a[2:] for a in x]==[b[2:] for b in w])
