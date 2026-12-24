# bwdph.py : Bitwig's own two mixes of each song, by DAWproject and by hand, one taken from the other
exec(open("bw.py").read().split('print(n,w)')[0])
for s in ("1 MIDI","2 Audio","3 Both"):
    for k in ("44","48","96"):
        D=f"{B}{s} {k} centre/"; f=[]
        for w in ("dp","hand"): f.append(find("a","wav","master"))
        cmp(f[0],f[1],f"{s} {k}")
