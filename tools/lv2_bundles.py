#!/usr/bin/env python3
"""Make Source/Engine/Lv2Bundles.h from the LV2 standard's .ttl files.

Kalibre gives lilv the LV2 standard's descriptions of itself (the .ttl files
kept with LV2's headers in ThirdParty/lv2/lv2) from inside the program, so
it needs no LV2 installed (0199 layer 7, piece 5c, step 9). This writes them
into a header: one bundle per folder that holds .ttl files, each file's text
as C++ raw string literals.

What the header holds is fixed by Kalibre's test (TestOwnLv2.cpp, "the LV2
standard's descriptions Kalibre carries"), which compares every file's text
with the answer kept in Tests/App/References/lv2/bundles.txt: folders and
files in name order, tabs written as four spaces. Written for Kalibre (decision
0201), not taken from anyone's script.

    python3 -I tools/lv2_bundles.py
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TTL_ROOT = ROOT / "ThirdParty" / "lv2" / "lv2"
HEADER = ROOT / "Source" / "Engine" / "Lv2Bundles.h"

MARK = "lv2ttl"           # the raw strings' delimiter
LONGEST = 8000            # MSVC refuses longer string literals, so a long file is cut

PREAMBLE = """// The LV2 standard's own descriptions of itself, built into Kalibre: every .ttl
// file of ThirdParty/lv2's LV2 headers (ISC, as LV2 is), by bundle. Made by
// tools/lv2_bundles.py (decision 0201); don't change it by hand. Lv2Host.cpp
// writes them to a folder of their own for lilv.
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

ENDING = """    };
}
} // namespace kal::lv2bundles
"""


def as_literals(text: str) -> str:
    """The text as raw string literals side by side, none longer than LONGEST."""
    if f'){MARK}"' in text:
        sys.exit(f"a .ttl file contains ){MARK}\", which would end its string early")
    chunks = [text[at:at + LONGEST] for at in range(0, max(len(text), 1), LONGEST)]
    return " ".join(f'R"{MARK}({chunk}){MARK}"' for chunk in chunks)


def bundle_folders():
    """Every folder under TTL_ROOT with .ttl files in it, in name order, the folder before what's in it."""
    folders = [TTL_ROOT] + sorted(p for p in TTL_ROOT.rglob("*") if p.is_dir())
    for folder in sorted(folders, key=lambda p: p.relative_to(TTL_ROOT).parts):
        files = sorted(p for p in folder.iterdir() if p.is_file() and p.suffix == ".ttl")
        if files:
            yield folder, files


def entry(path: pathlib.Path) -> str:
    text = path.read_text(encoding="utf-8").replace("\t", "    ")
    return f'        {{ "{path.name}",\n          {as_literals(text)} }}'


def main():
    blocks = []
    for folder, files in bundle_folders():
        inner = ",\n".join(entry(f) for f in files)
        blocks.append(f'    {{ "{folder.name}",\n      {{\n{inner}\n      }} }}')
    HEADER.write_text(PREAMBLE + ",\n".join(blocks) + "\n" + ENDING, encoding="utf-8", newline="\n")
    print(f"{len(blocks)} bundles written to {HEADER.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
