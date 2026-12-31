# Puts KalibreRender's fresh pictures over the user guide's and the main page's, on the Mac (it crops with sips):
#   KalibreRender <folder> 2 && python3 tools/guide_pictures.py <folder>
# Prints the ones it has no picture for: those are taken some other way.
import sys,os,shutil,subprocess,glob,re
R=sys.argv[1]; root=os.getcwd()
G={ "auto-cc":"19-auto-cc-piano-roll","chord-tones-and-velocity":"58-chord-tones-velocity-range-run","drum-pads":"50-drum-pads","kalibre-drums":"42-kalibre-drums",
 "fitted":"18-fitted-to-a-short-zone","fix-note-timings":"27-fix-note-timings-and-volume","ivi":"22-instant-virtual-instrument","jsfx":"21-jsfx-devices",
 "mixer-versions-cue":"16-mixer-versions-and-cue","range-muted":"30-range-and-muted-notes","synth-sampler":"13-synth-and-sampler","text-200":"8-text-200","text-75":"8-text-75","text-50":"8-text-50",
 "random-song":"40-random-song","sampler-slices":"37-sampler-slices","sounds-shuffled":"35-sounds-all-items-shuffled","window":"31-browser-plugins","orchestration-helper":"23-orchestration-helper-search"}
D={"auto-cc":"19-auto-cc-piano-roll","fitted-to-the-rack":"18-fitted-to-a-short-zone","toolbox":"28-toolbox-arrangement","window":"1-devices","orchestration-helper":"23-orchestration-helper-search"}
CROP={"browser-audio":("32-browser-audio",640,540,0,140),"patches":("10b-patches",640,1460,0,100),"song-versions":("41-song-versions",2880,192,0,1),"split-at-transients":("51-split-at-transients",1240,560,830,130)}
names={re.sub(r'^[0-9]+[a-g]?-','',os.path.basename(p))[:-4]:p for p in sorted(glob.glob(R+"/*.png"))}
left=[]
for d,M in(("docs/guide",G),("docs",D)):
    for p in sorted(glob.glob(d+"/*.png")):
        n=os.path.basename(p)[:-4]
        if d=="docs/guide" and n in CROP:
            s,w,h,x,y=CROP[n]; subprocess.run(["sips","-c",str(h),str(w),"--cropOffset",str(y),str(x),f"{R}/{s}.png","--out",p],check=True,capture_output=True); continue
        s=f"{R}/{M[n]}.png" if n in M else names.get(n)
        if s: shutil.copyfile(s,p)
        else: left.append(p)
print("left:",*left)
