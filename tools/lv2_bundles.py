#!/usr/bin/env python3
"""Writes Source/Engine/Lv2Bundles.h: the LV2 standard's own descriptions of
itself (every .ttl file in ThirdParty/lv2's LV2 headers), built into Kalibre so
its LV2 hosting can give them to lilv (0199 layer 7, piece 5c, step 9).

JUCE's generate_lv2_bundle_sources.py (JUCE 9.0.5), ported (AGPLv3, as JUCE's):
each folder with .ttl files is a bundle, each file's text a raw string in
pieces of 8,000 characters, each tab four spaces. The folders and files go in name order (JUCE's
went in the order its disk listed them). TestOwnLv2.cpp holds the result to
JUCE's juce_LV2Resources.h, file for file and byte for byte.

    python3 -I tools/lv2_bundles.py
"""
import os
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LV2 = os.path.join(HERE, "ThirdParty", "lv2", "lv2")
OUT = os.path.join(HERE, "Source", "Engine", "Lv2Bundles.h")

HEAD = """// The LV2 standard's own descriptions of itself, built into Kalibre: every .ttl
// file of ThirdParty/lv2's LV2 headers (ISC, as LV2 is), by bundle. Written by
// tools/lv2_bundles.py (JUCE's generate_lv2_bundle_sources.py, ported; 0199
// layer 7, piece 5c, step 9); don't change it by hand. Lv2Host.cpp writes them
// to a folder of their own for lilv, as JUCE's LV2 hosting does.
#pragma once

#include <vector>

namespace kal::lv2bundles
{
struct Resource
{
    const char* name;
    const char* contents;
};

struct Bundle
{
    const char* name;
    std::vector<Resource> contents;
};

inline std::vector<Bundle> all()
{
    return {
"""

TAIL = """    };
}
} // namespace kal::lv2bundles
"""


def literal(text):
    pieces = [text[i:i + 8000] for i in range(0, len(text), 8000)] or [""]
    for p in pieces:
        if ")lv2ttl\"" in p:
            sys.exit("a .ttl file holds the raw string's end marker")
    return " ".join('R"lv2ttl({})lv2ttl"'.format(p) for p in pieces)


def main():
    bundles = []
    for root, dirs, files in os.walk(LV2):
        dirs.sort()
        ttl = sorted(f for f in files if f.endswith(".ttl"))
        if not ttl:
            continue
        resources = []
        for name in ttl:
            with open(os.path.join(root, name), encoding="utf-8") as f:   # text, as JUCE's read it
                text = f.read().replace("\t", "    ")   # each tab four spaces, as JUCE's script made its whole file
                resources.append('        { "%s",\n          %s }' % (name, literal(text)))
        bundles.append('    { "%s",\n      {\n%s\n      } }' % (os.path.basename(root), ",\n".join(resources)))
    with open(OUT, "w", encoding="utf-8", newline="\n") as out:
        out.write(HEAD + ",\n".join(bundles) + "\n" + TAIL)
    print("%d bundles written to %s" % (len(bundles), os.path.relpath(OUT, HERE)))


if __name__ == "__main__":
    main()
