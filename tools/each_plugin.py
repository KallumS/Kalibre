# Every plug-in installed on this Mac opened in Kalibre, one at a time, each in a program of
# its own (Tests/App/TestEachPluginMac.mm says what's done with each):
#   python3 -I tools/each_plugin.py <folder for the answers> [first] [last] [--again]
# Kalibre's own plug-in list is copied, never written; its settings are in the folder given.
# One already answered is left out, so it can be stopped and gone on with; --again asks anew.
# answers.jsonl has a line each; `python3 -I tools/each_plugin.py <folder> --say` sums them up.
import json, os, re, shutil, signal, subprocess, sys, time
import xml.etree.ElementTree as ET
args = [a for a in sys.argv[1:] if not a.startswith('--')]
out = os.path.abspath(args[0]); os.makedirs(out, exist_ok=True)
repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
program = os.path.join(repo, 'build/KalibreAppTests_artefacts/Debug/KalibreAppTests')
theirs = os.path.expanduser('~/Library/Application Support/Kalibre/Plug-ins.xml')
answers = os.path.join(out, 'answers.jsonl')
LIMIT = 120   # seconds a plug-in may take before it's stopped

def listed():
    return [e.attrib for e in ET.parse(theirs).getroot() if e.tag == 'PLUGIN' and 'format' in e.attrib]

def told():
    got = {}
    if os.path.exists(answers):
        for l in open(answers, encoding='utf-8'):
            a = json.loads(l); got[a['at']] = a
    return got

def trouble(a):
    """What's wrong with one, in words; empty when nothing is."""
    t, L = [], a['lines']
    if a['ended'] == 'too long': t.append('stopped after %d seconds, at "%s"' % (LIMIT, a['stage']))
    elif a['ended'] < 0: t.append('crashed (signal %d) at "%s"' % (-a['ended'], a['stage']))
    elif a['ended'] > 0: t.append('a check failed at "%s"' % a['stage'])
    t += [l[8:] for l in L if l.startswith('trouble ')]
    n = {}
    for l in L:
        m = re.match(r'(rack|taller|window|bigger|back) size (\d+)x(\d+) (.*)', l)
        if m:
            r = dict(re.findall(r'(scale|on-screen|showing|spread|holder|alike) (\S+)', m[4])); r['w'], r['h'] = int(m[2]), int(m[3]); n[m[1]] = r
    for k, r in n.items():
        if r['w'] < 80 or r['h'] < 40: t.append('tiny %s: %dx%d' % (k, r['w'], r['h']))
        if float(r['spread']) < 1.5: t.append('blank %s' % k)
        if k in ('window', 'bigger') and any(abs(int(p) - q) > 2 for p, q in zip(r['holder'].split('x'), (r['w'], r['h']))): t.append('%s: %dx%d in a window of %s' % (k, r['w'], r['h'], r['holder']))
        if k in ('window', 'bigger') and min(map(float, r['showing'].split('x'))) < .98: t.append('%s cut off: %s showing' % (k, r['showing']))
        if k in ('rack', 'taller', 'back') and float(r['showing'].split('x')[1]) < .98: t.append('%s cut off below: %s showing' % (k, r['showing']))
    for l in L:
        m = re.match(r'alike rack (\S+) taller (\S+)', l)
        if m:
            for k, v in zip(('rack', 'taller'), m.groups()):
                if 0 <= float(v) < .85 or -1 < float(v) < 0: t.append('%s not as its own window (%s alike)' % (k, v))
    if 'bigger' in n and -1 < float(n['bigger'].get('alike', '1')) < .7: t.append('bigger not as it was (%s alike)' % n['bigger']['alike'])
    t += [l for l in L if l.startswith('left behind')]
    t += sorted({l[:160] for l in L if l.startswith('asks ')})
    return t

if '--say' in sys.argv:
    got = told()
    bad = {k: trouble(a) for k, a in sorted(got.items())}
    print(len(got), 'opened,', sum(1 for t in bad.values() if not t), 'with nothing to say')
    for k, t in bad.items():
        if t: print('%4d %-34s %-9s %s' % (k, got[k]['name'][:34], got[k]['format'], '; '.join(t)))
    sys.exit()

all_ = listed(); got = {} if '--again' in sys.argv else told()
first = int(args[1]) if len(args) > 1 else 0
last = int(args[2]) if len(args) > 2 else len(all_) - 1
for i in range(first, last + 1):
    p = all_[i]
    if i in got or p['format'] == 'Kalibre': continue
    folders = os.path.join(out, 'folders'); shutil.rmtree(folders, ignore_errors=True)
    os.makedirs(os.path.join(folders, 'Support')); shutil.copy(theirs, os.path.join(folders, 'Support'))
    pictures = os.path.join(out, 'pictures', '%03d' % i); shutil.rmtree(pictures, ignore_errors=True); os.makedirs(pictures)
    env = dict(os.environ, KALIBRE_TRY='|'.join((p['format'], p['file'], p['name'])), KALIBRE_TRY_OUT=pictures, KALIBRE_FOLDERS=folders)
    log = os.path.join(pictures, 'log.txt'); began = time.time()
    with open(log, 'wb') as f:
        q = subprocess.Popen([program, 'one by one: '], stdout=f, stderr=subprocess.STDOUT, env=env)
        try: ended = q.wait(LIMIT)
        except subprocess.TimeoutExpired: q.kill(); q.wait(); ended = 'too long'   # only the one started here
    lines = [l[4:].rstrip('\n') for l in open(log, encoding='utf-8', errors='replace') if l.startswith('TRY ')]
    a = dict(at=i, name=p['name'], maker=p.get('manufacturer', ''), format=p['format'], ended=ended, took=round(time.time() - began, 1),
             stage=next((l[6:] for l in reversed(lines) if l.startswith('stage ')), 'starting'), lines=lines)
    with open(answers, 'a', encoding='utf-8') as f: f.write(json.dumps(a) + '\n')
    print(i, p['name'], p['format'], a['took'], 's', '; '.join(trouble(a)) or 'fine', flush=True)
