# Compiles Kalibre's files with JUCE's folders left off the include path (syntax
# only) and counts the errors each gives: what's left to move off JUCE (0199 layer 7).
#   python3 -I tools/nojuce.py "$PWD" "Source/(App|Engine|Framework)/" [show]
# The first argument is the repository (its build/compile_commands.json is read),
# the second a pattern for the files, a third prints each file's errors. JUCE's
# headers are stood in for by empty ones, so only what a file itself names of JUCE's
# is counted. Tests, ThirdParty and _deps are left out.
import json, os, re, shlex, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
repo = sys.argv[1]; pattern = re.compile(sys.argv[2]); show = len(sys.argv) > 3
cmds = json.load(open(os.path.join(repo, 'build', 'compile_commands.json')))
stubs = tempfile.mkdtemp (prefix='nojuce-')
for m in ['juce_core', 'juce_events', 'juce_data_structures', 'juce_graphics', 'juce_gui_basics', 'juce_gui_extra',
          'juce_audio_basics', 'juce_audio_devices', 'juce_audio_formats', 'juce_audio_processors', 'juce_audio_utils',
          'juce_audio_processors_headless', 'juce_dsp', 'juce_osc', 'juce_video', 'juce_midi_ci']:
    os.makedirs (os.path.join (stubs, m), exist_ok=True)
    open (os.path.join (stubs, m, m + '.h'), 'w').close()
seen = {}
for c in cmds:
    f = c['file']
    if not pattern.search(f) or f in seen: continue
    if '/Tests/' in f or '_deps' in f or 'ThirdParty' in f: continue
    seen[f] = c
def run(c):
    args = shlex.split(c['command']) if 'command' in c else c['arguments']
    out = []; skip = False
    for i, a in enumerate(args):
        if skip: skip = False; continue
        if a in ('-o',): skip = True; continue
        if a.startswith('-I') or a in ('-isystem', '-iquote'):
            p = a[2:] if a.startswith('-I') and len(a) > 2 else (args[i + 1] if i + 1 < len(args) else '')
            if 'juce' in p.lower() or 'JuceLibraryCode' in p:
                if not a.startswith('-I') or len(a) == 2: skip = True
                continue
        if a.startswith('-DJUCE') or a.startswith('-DJucePlugin'): continue
        out.append(a)
    if '-c' in out: out.remove('-c')
    out += ['-I' + stubs, '-fsyntax-only', '-ferror-limit=0']
    r = subprocess.run(out, cwd=c['directory'], capture_output=True, text=True)
    errs = [l for l in r.stderr.splitlines() if ' error:' in l]
    return c['file'], errs
with ThreadPoolExecutor(8) as ex:
    res = list(ex.map(run, seen.values()))
total = 0
for f, errs in sorted(res, key=lambda x: -len(x[1])):
    total += len(errs)
    if errs or show: print(f"{len(errs):5d}  {os.path.relpath(f, repo)}")
    if show:
        for e in errs[:400]: print('       ', e.replace(repo + '/', ''))
print(f"{total} errors in {len(res)} files")
