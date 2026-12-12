#!/usr/bin/env python3
"""Counts JUCE's foundation types in Kalibre's code, folder by folder (stage 3, 0194).

    python3 tools/juce_uses.py            # a table: each folder, each type
    python3 tools/juce_uses.py --files    # the 25 files with the most, and their counts

Stage 3 moves Kalibre's text, files, threads, timers, messages, JSON and XML
from JUCE's types to Kalibre's own (kf::String, kf::File, ...); this is the
number that should go down, folder by folder. Words in comments and strings
are counted too: it's a guide, not a proof. Run from Kalibre's root.
"""

import os
import re
import sys

FOLDERS = ["Source/Engine", "Source/App", "Source/Script", "Tests/App", "tools"]
TYPES = ["String", "StringArray", "File", "Thread", "Timer", "MessageManager",
         "var", "JSON", "XmlElement", "ValueTree", "toStdString"]
PATTERNS = {t: re.compile(r"(?<![\w:])(?:juce::)?" + t + r"\b" if t != "toStdString" else r"\btoStdString\b")
            for t in TYPES}
# kf's own of the same name aren't JUCE's.
OWN = re.compile(r"\bkf::(String|File|Thread|Timer)\b")


def sources(folder):
    for root, _, names in os.walk(folder):
        for n in names:
            if n.endswith((".cpp", ".h", ".mm")):
                yield os.path.join(root, n)


def count(path):
    text = OWN.sub("", open(path, encoding="utf-8", errors="replace").read())
    return {t: len(p.findall(text)) for t, p in PATTERNS.items()}


def main():
    per_file = {}
    for folder in FOLDERS:
        for path in sources(folder):
            per_file[path] = count(path)

    if "--files" in sys.argv:
        ranked = sorted(per_file.items(), key=lambda kv: -sum(kv[1].values()))[:25]
        for path, c in ranked:
            print(f"{sum(c.values()):6}  {path}  " + ", ".join(f"{t} {n}" for t, n in c.items() if n))
        return

    print(f"{'folder':16}" + "".join(f"{t[:11]:>12}" for t in TYPES) + f"{'all':>8}")
    total = {t: 0 for t in TYPES}
    for folder in FOLDERS:
        sums = {t: sum(c[t] for p, c in per_file.items() if p.startswith(folder + "/")) for t in TYPES}
        for t in TYPES:
            total[t] += sums[t]
        print(f"{folder:16}" + "".join(f"{sums[t]:12}" for t in TYPES) + f"{sum(sums.values()):8}")
    print(f"{'all':16}" + "".join(f"{total[t]:12}" for t in TYPES) + f"{sum(total.values()):8}")


if __name__ == "__main__":
    main()
