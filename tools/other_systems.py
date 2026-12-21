# Builds the Windows or Linux parts of files on the Mac, before CI does (0199 layer 7):
#   python3 -I tools/other_systems.py "$PWD" <linux|windows> <report> <files…>
# Each file is checked (-fsyntax-only, the flags of build/compile_commands.json) with
# Source/Framework/BuiltFor.h set for the other system for the while, then put back with its
# time kept, so nothing rebuilds. Not built: what needs that system's own headers (windows.h,
# X11, ALSA, JACK, Windows' MIDI and sound) or JUCE's parts only for it, which the report shows
# as a header missing or errors about `md`, `wa`, `jack` and the like; read those by eye.
import json,subprocess,shlex,os,sys,shutil
repo,sysname,outp=sys.argv[1:4]; files=sys.argv[4:]
cc=json.load(open(os.path.join(repo,'build/compile_commands.json')))
byfile={os.path.normpath(x['file']):x for x in cc}
bf=os.path.join(repo,'Source/Framework/BuiltFor.h'); keep=bf+'.synchk-keep'
shutil.copy2(bf,keep)
try:
    t=open(bf).read()
    w,l='1' if sysname=='windows' else '0','1' if sysname=='linux' else '0'
    i=t.index('#if defined (_WIN32)'); j=t.index('#ifndef KF_WINDOWS')
    t=t[:i]+f'#define KF_WINDOWS {w}\n#define KF_MAC 0\n#define KF_LINUX {l}\n'+t[j:]
    open(bf,'w').write(t)
    res=[]
    for f in files:
        full=os.path.normpath(os.path.join(repo,f))
        c=byfile.get(full)
        if c is None:   # a file Mac builds don't compile: a neighbour's flags
            d=os.path.dirname(full)
            c=next((x for k,x in byfile.items() if os.path.dirname(k)==d and k.endswith('.cpp')),None)
        if c is None: res.append(f'{f}: no flags'); continue
        args=shlex.split(c['command']) if 'command' in c else list(c['arguments'])
        out=[];skip=False
        for a in args:
            if skip: skip=False; continue
            if a in('-o','-c'): skip=True; continue
            if os.path.normpath(os.path.join(c['directory'],a))==os.path.normpath(c['file']): continue
            out.append(a)
        if f.endswith('.mm'): out=[a for a in out if a!='-ObjC++']; continue
        r=subprocess.run(out+['-fsyntax-only','-w','-ferror-limit=40',full],cwd=c['directory'],capture_output=True,text=True)
        errs=[x for x in r.stderr.split('\n') if ' error: ' in x]
        fatal=[x for x in errs if 'file not found' in x]
        res.append(f'{f}: {len(errs)} errors'+(' (a header missing: '+fatal[0].split("error: ")[1][:80]+')' if fatal else ''))
        for e in errs[:15]: res.append('   '+e.replace(repo+'/','')[:260])
    open(outp,'w').write('\n'.join(res)+'\n')
finally:
    shutil.copy2(keep,bf); os.remove(keep)
print('done')
