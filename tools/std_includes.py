# Kalibre's files that use a standard part without including its header, themselves or
# through a Kalibre header that does (0199 layer 7): the Mac's and Linux's libraries bring
# many in by the way, and JUCE's headers brought the rest; Windows' doesn't. Build 905
# failed on Windows on three such files once JUCE's includes left Kalibre's headers.
#   python3 -I tools/std_includes.py "$PWD"
# (std::move, std::pair, std::size and the like come with nearly every standard header, so
# <utility> and <iterator> aren't asked for. Files that include JUCE are left out. Raw
# text, R"(...)", is skipped: a shader's #include is the card's, not C++'s; Build 906's
# Mac found no Metal when one was put there by hand.)
import re,os,sys,subprocess
repo=sys.argv[1]; os.chdir(repo)
need={'array':r'std::array\b','optional':r'std::(optional|nullopt)\b','functional':r'std::function\b','atomic':r'std::atomic\b','mutex':r'std::(mutex|lock_guard|unique_lock|scoped_lock)\b',
 'map':r'std::map\b','set':r'std::set\b','unordered_map':r'std::unordered_map\b','unordered_set':r'std::unordered_set\b','vector':r'std::vector\b','memory':r'std::(unique_ptr|shared_ptr|make_unique|make_shared|weak_ptr)\b',
 'string':r'std::(string|to_string)\b','deque':r'std::deque\b','variant':r'std::(variant|get_if|holds_alternative)\b','thread':r'std::thread\b','condition_variable':r'std::condition_variable\b',
 'chrono':r'std::chrono\b','cmath':r'std::(sqrt|pow|sin|cos|exp|log10|log|floor|ceil|fabs|isnan|isinf|round|lround|fmod|tan|atan2|hypot|copysign)\b','algorithm':r'std::(sort|stable_sort|find|find_if|min_element|max_element|remove_if|reverse|fill|copy|count|count_if|any_of|all_of|none_of|lower_bound|upper_bound|clamp|unique|rotate|max|min)\b',
 'cstring':r'std::(memcpy|memset|memcmp|strlen|strcmp)\b','limits':r'std::numeric_limits\b','numeric':r'std::(accumulate|iota|gcd|lcm)\b','random':r'std::(mt19937|uniform_real_distribution|uniform_int_distribution|random_device)\b',
 'tuple':r'std::(tuple|tie|make_tuple)\b','span':r'std::span\b','list':r'std::list\b','sstream':r'std::(ostringstream|istringstream|stringstream)\b','cstdio':r'std::(printf|snprintf|fprintf|fopen|fclose)\b'}
inc=re.compile(r'#\s*include\s*[<"]([^>"]+)[>"]')
files=subprocess.run(['git','ls-files','Source','Tests','tools'],capture_output=True,text=True).stdout.split()
files=[f for f in files if f.endswith(('.h','.cpp','.mm')) and not f.startswith('Source/ThirdParty') and '/ThirdParty/' not in f]
byname={}
for f in files: byname.setdefault(os.path.basename(f),[]).append(f)
cache={}
raw=re.compile(r'R"([^(\s]*)\((.*?)\)\1"',re.S)   # raw text (a shader's, Build 906): neither its includes nor its words count
def strip(t):
    t=raw.sub('""',t); t=re.sub(r'//[^\n]*','',t); t=re.sub(r'/\*.*?\*/','',t,flags=re.S); t=re.sub(r'"(\\.|[^"\\\n])*"','""',t); return t
def provided(f,seen):
    # standard headers this file includes, itself or through Kalibre's headers
    if f in cache: return cache[f]
    if f in seen: return set()
    seen.add(f)
    out=set()
    try: t=raw.sub('""',open(f,errors='replace').read())
    except: return out
    for m in inc.finditer(t):
        h=m.group(1)
        if '/' not in h and '.' not in h: out.add(h)
        elif os.path.basename(h) in byname:
            cand=[c for c in byname[os.path.basename(h)] if c.endswith(h)] or byname[os.path.basename(h)]
            local=os.path.join(os.path.dirname(f),h)
            target=os.path.normpath(local) if os.path.exists(local) else cand[0]
            out|=provided(target,seen)
    cache[f]=out
    return out
plain={'cstddef','cstring','cstdlib','cstdio','cwchar','string','cmath','algorithm','memory','functional'}   # each brings it
bad=0
for f in sorted(files):
    if f.endswith('Juce.h') or f.endswith('Juce.cpp'): pass
    t=strip(open(f,errors='replace').read())
    usesjuce='juce_' in open(f,errors='replace').read() or 'JuceForTests' in open(f,errors='replace').read()
    have=provided(f,set())
    # JUCE's own headers bring all of these, as on every system
    if any(h.startswith('juce_') for h in have) or usesjuce: continue
    miss=[h for h,r in need.items() if re.search(r,t) and h not in have]
    # size_t without std:: in front: Linux's <vector> alone has only std::size_t (Build 948).
    if re.search(r'(?<![:\w])size_t\b',t) and not have & plain: miss.append('cstddef')
    if miss: bad+=1; print(f+': '+' '.join(miss))
print(bad,'files')
