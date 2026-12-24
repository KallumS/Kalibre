# two.py A.wav B.wav : two 32-bit float mixes, a second at a time: levels, what's left when one's taken from the other
import sys,struct,array,math
def read(p):
    b=open(p,"rb").read(); i=12
    while i<len(b):
        k,n=b[i:i+4],struct.unpack("<I",b[i+4:i+8])[0]
        if k==b"data": a=array.array("f"); a.frombytes(b[i+8:i+8+n]); return a
        i+=8+n+(n&1)
db=lambda v:20*math.log10(max(v,1e-10)); rms=lambda x:math.sqrt(sum(v*v for v in x)/max(1,len(x)))
a,b=read(sys.argv[1]),read(sys.argv[2]); m=min(len(a),len(b)); print(len(a)//2,len(b)//2); w=96000
for i in range(0,m,w):
    x,y=a[i:min(m,i+w)],b[i:min(m,i+w)]; d=[p-q for p,q in zip(x,y)]; print(f"{i//w:3} level {db(rms(x)):7.2f} {db(rms(y)):7.2f}  difference peak {db(max(map(abs,d))):7.1f} average {db(rms(d)):7.1f}")
