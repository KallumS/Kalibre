import os
# unique.py : each song's DAWproject again with every preset named for what's in it (and the song), nothing else touched: Bitwig
# unpacks presets into one folder for all songs and never replaces a file that's there, so "id14.vstpreset" was another song's.
import zipfile,glob,os,uuid,hashlib
B=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests/"
for f in sorted(glob.glob(B+"[0-9]*/*.dawproject")):
    z=zipfile.ZipFile(f); x=z.read("project.xml").decode(); m={}
    for n in z.namelist():
        if n.startswith("plugins/"): e=os.path.splitext(n)[1]; m[n]="plugins/"+str(uuid.uuid5(uuid.NAMESPACE_URL,n+hashlib.sha256(z.read(n)).hexdigest()))+e; assert x.count(f'"{n}"')==1,(f,n); x=x.replace(f'"{n}"',f'"{m[n]}"')
    d=os.path.dirname(f)+"/unique"; os.makedirs(d,exist_ok=True)
    with zipfile.ZipFile(d+"/"+os.path.basename(f),"w",zipfile.ZIP_DEFLATED) as o:
        for n in z.namelist(): o.writestr(m.get(n,n),x if n=="project.xml" else z.read(n))
    print(os.path.basename(f),len(m))
