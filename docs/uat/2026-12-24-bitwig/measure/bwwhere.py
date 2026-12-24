# bwwhere.py A B : where two files differ, in beats at 120, a line per half beat
exec(open("bw.py").read().split('print(n,w)')[0])
a,ra=read(sys.argv[1]); b,_=read(sys.argv[2]); q=min(len(a),len(b)); d=np.abs(a[:q]-b[:q]).max(1); h=ra//4
for i in range(0,q-h,h):
    v=d[i:i+h].max()
    if v>1e-5: j=np.argmax(d[i:i+h]>1e-6); print(f"beat {(i+j)/ra*2+1:.4f} peak {20*np.log10(v):.1f}")
