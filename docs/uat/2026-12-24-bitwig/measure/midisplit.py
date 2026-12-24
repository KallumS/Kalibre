import os
# midisplit.py : Kalibre's MIDI export, a file for each track, for Bitwig's browser
import struct,os,re
src=os.path.expanduser("~/Documents/Kalibre Share/Cubase tests/1 MIDI 48 centre/Kalibre MIDI.mid"); L=os.path.expanduser("~/Documents/Bitwig Studio/Library/Kalibre tests/")
b=open(src,"rb").read(); fmt,n,div=struct.unpack(">HHH",b[8:14]); i=14; tr=[]
while i<len(b): k=struct.unpack(">I",b[i+4:i+8])[0]; tr.append(b[i+8:i+8+k]); i+=8+k
print(fmt,n,div)
for t in tr:
    m=re.search(rb"\xff\x03(.)",t,re.S); name=t[m.end():m.end()+m.group(1)[0]].decode() if m else "none"; print(name,len(t))
    if len(t)>60: open(L+f"notes {name}.mid","wb").write(b"MThd"+struct.pack(">IHHH",6,0,1,div)+b"MTrk"+struct.pack(">I",len(t))+t)
