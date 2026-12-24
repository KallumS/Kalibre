import os
# bwhen.py SONG TRACK [dp|hand] : where in time what's left is, and whether it's a shift
exec(open(os.path.expanduser("~")+"/Documents/Kalibre Share/Kalibre-git/build/scripts/23-december/audio-uat/measure.py").read().split('if __name__')[0])
import sys,glob
B=os.path.expanduser("~")+"/Documents/Kalibre Share/Bitwig tests/"; n,t=sys.argv[1:3]; w=sys.argv[3] if len(sys.argv)>3 else "dp"
A,r=read(f"{B}{n}/tracks/Kalibre - {t}.wav"); C,_=read(glob.glob(f"{B}{n}/{w}/a/*{t}.wav")[0]); d=np.abs(A[:len(C)]-C[:len(A)]).max(1); step=r//24   # 1/12 beat at 120
bad=[(i/24*2,float(db(d[i*step:(i+1)*step].max()+1e-12))) for i in range(len(d)//step)]
print(n,t,"windows over -80 dB:",sum(v>-80 for _,v in bad),"of",len(bad)); print(" ".join(f"{b:.2f}:{v:.0f}" for b,v in bad if v>-80)[:1200])
on=[i for i in range(1,len(d)) if d[i]>1e-4 and (i<2 or d[max(0,i-200):i].max()<1e-4)][:12]; print("starts at samples",on,"beats",[round(i/r*2,4) for i in on])
