# Before CI (0199 layer 7, piece 9): a preprocessor line (#if, #endif…) inside a CHECK's or
# REQUIRE's brackets, which the Mac's and Linux's compilers take and Windows' MSVC refuses
# (Build 910 didn't build on Windows for it). Run from the repo: python3 -I tools/macro_hashes.py
import glob,re,sys
for f in sorted(glob.glob("Tests/App/*.cpp")+glob.glob("Tests/App/*.mm")+glob.glob("Tests/App/*.h")+glob.glob("Tests/Core/*.cpp")):
    lines=open(f,encoding="utf-8",errors="replace").read().split("\n")
    depth=0; inmac=False; start=0
    for i,l in enumerate(lines):
        code=re.sub(r'"(?:[^"\\]|\\.)*"|//.*$',"",l)
        if inmac and code.lstrip().startswith("#"):
            print(f"{f}:{i+1} (macro from {start}): {l.strip()[:70]}")
        if not inmac:
            m=re.search(r'\b(CHECK\w*|REQUIRE\w*)\s*\(',code)
            if m: inmac=True; depth=0; start=i+1; code=code[m.end()-1:]
        if inmac:
            for ch in code:
                if ch=='(': depth+=1
                elif ch==')':
                    depth-=1
                    if depth==0: inmac=False; break
