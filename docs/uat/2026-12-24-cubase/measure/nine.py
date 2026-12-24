# nine.py : "8 All nine" and "8 Both", their DAWprojects straight from Kalibre, for Cubase to open
import sys; sys.path.insert(0,__import__("os").path.expanduser("~/Documents/Kalibre Share/Kalibre-git/build/scripts/24-december")); from lib import *
C=os.path.expanduser("~/Documents/Kalibre Share/Cubase tests"); s=json.load(open(H+"/songs.json"))["8 All nine 48"]
A,B=C+"/8 All nine 48",C+"/8 Both 48 centre"
for d in(A,B): os.makedirs(d+"/Cubase from DAWproject",exist_ok=True)
o=run([dict(song=s["file"],rate=48000,params=s["params"],settle=300,save=A+"/8 All nine 48.kalibre"),
 dict(song=A+"/8 All nine 48.kalibre",rate=48000,settle=300,dawproject=A+"/8 All nine 48.dawproject",out=[dict(file=A+"/Kalibre WAV 32.wav",bits=32,end=66.0)]),
 dict(song=C+"/3 Both 48 centre/3 Both 48 centre.kalibre",rate=48000,settle=300,dawproject=B+"/8 Both 48 centre.dawproject",out=[dict(file=B+"/Kalibre WAV 32.wav",bits=32,end=16.0)])],"nine")
