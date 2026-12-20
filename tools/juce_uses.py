#!/usr/bin/env python3
"""Counts JUCE's foundation types in Kalibre's code, folder by folder (stage 3, 0194).

    python3 tools/juce_uses.py            # a table: each folder, each type
    python3 tools/juce_uses.py --files    # the 25 files with the most, and their counts
    python3 tools/juce_uses.py --audio    # JUCE's audio-file classes, file by file (stage 4, 0195)
    python3 tools/juce_uses.py --ui       # JUCE's window side, by kind and file by file (stage 5b, 0197)
    python3 tools/juce_uses.py --everything [--files]   # every JUCE name, by JUCE's module (stage 6, 0199)
    python3 tools/juce_uses.py --everything --write-names   # JUCE's names into tools/juce_names.txt, from its source

Stage 3 moves Kalibre's text, files, threads, timers, messages, JSON and XML
from JUCE's types to Kalibre's own (kf::String, kf::File, ...); this is the
number that should go down, folder by folder. Words in comments and strings
are counted too: it's a guide, not a proof. Run from Kalibre's root.

"edge" counts the uses on lines that override one of JUCE's own virtual
calls (a processor's getName, an editor's paint): those keep JUCE's types
until the class itself stops being JUCE's (its own stage), so "to move" is
what layer 6 can move now.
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
OWN = re.compile(r"\bkf::(String|File|Thread|Timer|XmlElement|ValueTree|var|json)\b|^\s*#include.*$", re.M)


def sources(folder):
    for root, _, names in os.walk(folder):
        for n in names:
            if n.endswith((".cpp", ".h", ".mm")):
                yield os.path.join(root, n)


def count(path, edge=False):
    text = OWN.sub("", open(path, encoding="utf-8", errors="replace").read())
    if edge:
        text = "\n".join(l for l in text.split("\n") if "override" in l)
    return {t: len(p.findall(text)) for t, p in PATTERNS.items()}


AUDIO = re.compile(r"(?<![\w:])(?:juce::)?(AudioFormatManager|AudioFormatReader|AudioFormatWriter|AudioFormatWriterOptions|"
                   r"AudioFormat|WavAudioFormat|AiffAudioFormat|FlacAudioFormat|OggVorbisAudioFormat|OpusAudioFormat|"
                   r"MP3AudioFormat|CoreAudioFormat|WindowsMediaAudioFormat|MemoryMappedAudioFormatReader|"
                   r"AudioFormatReaderSource|AudioSubsectionReader|BufferingAudioReader)\b")
# Where JUCE's are still meant to be: the switch back to them (KALIBRE_JUCE_AUDIO_FILES)
# and the tests that compare Kalibre's own with them.
AUDIO_KEPT = ("Source/Engine/AudioFiles.cpp", "Tests/")


def audio():
    total = 0
    for folder in FOLDERS:
        for path in sorted(sources(folder)):
            text = "\n".join(l for l in open(path, encoding="utf-8", errors="replace").read().split("\n")
                             if not l.lstrip().startswith("//"))
            n = len(AUDIO.findall(text))
            if n == 0:
                continue
            kept = path.startswith(AUDIO_KEPT)
            print(f"{n:6}  {path}" + ("  (kept: the switch back, or a test against JUCE)" if kept else ""))
            if not kept:
                total += n
    print(f"{total:6}  in Kalibre's own code (stage 4 takes this to 0)")


# JUCE's window side (stage 5b, 0197), in the layer that replaces each.
UI_KINDS = {
    "views (layer 2)": ["Component", "MouseEvent", "MouseWheelDetails", "KeyPress", "ModifierKeys", "Desktop",
                        "ComponentPeer", "FocusChangeType", "Graphics", "Image", "Font", "FontOptions", "Path",
                        "GlyphArrangement", "AttributedString", "TextLayout", "AffineTransform", "Justification",
                        "VBlankAttachment", "FileDragAndDropTarget", "DragAndDropContainer", "DragAndDropTarget",
                        "TooltipClient", "SettableTooltipClient"],
    "menus and questions (layer 3)": ["PopupMenu", "MenuBarModel", "AlertWindow", "NativeMessageBox", "FileChooser",
                                      "ModalComponentManager", "CallOutBox"],
    "controls (layer 4)": ["Button", "TextButton", "ToggleButton", "DrawableButton", "ShapeButton", "Slider", "ComboBox",
                           "Label", "ListBox", "ListBoxModel", "TableListBox", "TreeView", "TreeViewItem", "Viewport",
                           "ScrollBar", "TooltipWindow", "LookAndFeel", "LookAndFeel_V4", "GroupComponent",
                           "ProgressBar", "TabbedComponent", "TabbedButtonBar"],
    "text (layer 5)": ["TextEditor", "CodeEditorComponent", "TextInputTarget"],
    "windows (layer 6)": ["DocumentWindow", "ResizableWindow", "TopLevelWindow", "DialogWindow", "ComponentBoundsConstrainer",
                          "ResizableCornerComponent", "ResizableBorderComponent", "AccessibilityHandler",
                          "AccessibilityRole", "JUCEApplication", "JUCEApplicationBase"],
}
UI_PATTERNS = {kind: re.compile(r"(?<![\w:])(?:juce::)?(" + "|".join(names) + r")\b") for kind, names in UI_KINDS.items()}
UI_OWN = re.compile(r"\bkf::(ui|draw|gpu)::\w+|^\s*#include.*$|//.*$", re.M)
UI_FOLDERS = ["Source/App", "Source/Engine", "Source/Script"]
# The bridges that carry Kalibre's own on JUCE's until its windows are Kalibre's (layer 6).
UI_KEPT = ("Source/App/UiJuce.", "Source/App/DrawJuce.")


def ui():
    per_file = {}
    for folder in UI_FOLDERS:
        for path in sorted(sources(folder)):
            text = UI_OWN.sub("", open(path, encoding="utf-8", errors="replace").read())
            c = {kind: len(p.findall(text)) for kind, p in UI_PATTERNS.items()}
            if sum(c.values()):
                per_file[path] = c
    kept = {p: c for p, c in per_file.items() if p.startswith(UI_KEPT)}
    per_file = {p: c for p, c in per_file.items() if not p.startswith(UI_KEPT)}
    if "--files" in sys.argv:
        for path, c in sorted(per_file.items(), key=lambda kv: -sum(kv[1].values())):
            print(f"{sum(c.values()):6}  {path}  " + ", ".join(f"{k.split(' (')[0]} {n}" for k, n in c.items() if n))
        for path, c in sorted(kept.items()):
            print(f"{sum(c.values()):6}  {path}  (kept: the bridge to JUCE's windows, until layer 6)")
        return
    total = 0
    for kind in UI_KINDS:
        n = sum(c[kind] for c in per_file.values())
        files = sum(1 for c in per_file.values() if c[kind])
        total += n
        print(f"{n:7}  {kind}, in {files} files")
    print(f"{total:7}  JUCE's window side in Kalibre's own code, in {len(per_file)} files (stage 5b takes this to 0)")
    print(f"{sum(sum(c.values()) for c in kept.values()):7}  in the bridges to JUCE's windows (UiJuce, DrawJuce), kept until layer 6")


# Everything of JUCE's (stage 6, 0199): each class, struct and helper JUCE's
# modules declare, found by name in Kalibre's code, counted under the module
# that declares it. The names come from JUCE's own headers (fetched by CMake into
# build/_deps/juce-src). A name Kalibre declares itself too (kf's, Core's) is
# counted only written juce::Name, unless the file uses JUCE's namespace whole;
# JUCE_ macros count. A guide, not a proof: a word of Kalibre's that's a JUCE name
# (an enum's Size) counts too.
# Core has none, by its rule (0001): words there that are JUCE's names too (Size, Random) aren't JUCE's.
EVERY_FOLDERS = ["Source/App", "Source/Engine", "Source/Framework", "Source/Script", "Tests/App", "tools"]
JUCE_SRC = "build/_deps/juce-src/modules"
HELPERS = ["jmin", "jmax", "jlimit", "jmap", "roundToInt", "isPositiveAndBelow", "approximatelyEqual",
           "Decibels", "MathConstants", "ignoreUnused", "approximatelyEqual", "nextPowerOfTwo"]


# Words in a file that are JUCE's names but someone else's there, each with whose.
NOT_JUCES = {
    "Source/Framework/WindowLinux.cpp": {"KeyPress"},          # X11's key event
    "Tests/App/TestOwnWindowLinux.cpp": {"KeyPress"},          # X11's key event
    "Source/Engine/AuHost.mm": {"AudioUnitEvent"},             # Apple's AudioToolbox type
    "Source/Engine/LadspaAbi.h": {"Gain"},                     # a parameter's name in LADSPA's own interface
    "Source/App/Browser.h": {"Plugins"},                       # the browser's own tab
    # The copy of libvorbis JUCE carried (ThirdParty/codecs, kept to the byte) names these two,
    # JUCE's own lines in it; Kalibre's settings for building it define them.
    "Source/Framework/codecs/CodecSettings.h": {"JUCE_MSVC", "JUCE_CDECL"},
}


# JUCE's names, written down (0199 layer 7, piece 9) so the count still works once JUCE's
# download has gone: "Name module" a line, from JUCE 9.0.5's headers (--write-names).
NAMES_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "juce_names.txt")


def juce_names():
    if not os.path.isdir(JUCE_SRC) or "--write-names" not in sys.argv and os.path.isfile(NAMES_FILE):
        names = {}
        for line in open(NAMES_FILE, encoding="utf-8"):
            if line.strip() and not line.startswith("#"):
                n, module = line.split()
                names[n] = module
        return names
    return names_from_source()


def names_from_source():
    # JUCE's own names are declared at the start of a line in its namespace; what's
    # indented is nested in a class (counted with it), and the SDKs it carries
    # (VST3's, in format_types) and its systems' code (native) aren't JUCE's API.
    decl = re.compile(r"^(?:template\s*<[^>]*>\s*)?(?:class|struct|enum class|enum)\s+(?:JUCE_API\s+)?(?:JUCE_\w+\s+)?([A-Z]\w+)\b(?!\s*;)", re.M)
    names = {}
    for module in sorted(os.listdir(JUCE_SRC)):
        root = os.path.join(JUCE_SRC, module)
        if not os.path.isdir(root):
            continue
        for path in sources(root):
            if not path.endswith(".h") or "/native/" in path or "/detail/" in path or "/VST3_SDK/" in path or "/LV2_SDK/" in path \
                    or "/codecs/" in path:   # the libraries JUCE carries (Opus's OggOpusFile) aren't its API
                continue
            for n in decl.findall(open(path, encoding="utf-8", errors="replace").read()):
                names.setdefault(n, module)
    for h in HELPERS:
        names.setdefault(h, "juce_core")
    return names


def own_names():
    decl = re.compile(r"^\s*(?:class|struct|enum class|enum|using)\s+([A-Z]\w+)\b(?!\s*;)", re.M)
    # A helper of JUCE's name Kalibre declares itself (kf's roundToInt, jlimit): a function
    # with a type before it, at a line's start (a call has none).
    # And a function of Kalibre's own of a JUCE name (ImGui's Lua NewLine), declared with its type.
    function = re.compile(r"^\s*(?:static\s+|inline\s+)*(?:int|void|bool|float|double)\s+([A-Z]\w+)\s*\(", re.M)
    helper = re.compile(r"^\s*(?:template\s*<[^>]*>\s*)?(?:(?:inline|constexpr|static|\[\[nodiscard\]\])\s+)*"
                        r"(?:int|float|double|bool|void|auto|T|Type|FloatType|ValueType|int64_t)\s+(" + "|".join(HELPERS) + r")\s*\(", re.M)
    found = set()
    for folder in ["Source"]:   # Kalibre's own of the same name (its Controller, kf's String) aren't JUCE's
        for path in sources(folder):
            text = open(path, encoding="utf-8", errors="replace").read()
            found.update(decl.findall(text))
            found.update(helper.findall(text))
            found.update(function.findall(text))
    return found


def everything():
    names = juce_names()
    if "--write-names" in sys.argv:
        with open(NAMES_FILE, "w", encoding="utf-8") as f:
            f.write("# JUCE 9.0.5's names, by module, for tools/juce_uses.py --everything (0199 layer 7, piece 9)\n")
            for n in sorted(names):
                f.write(f"{n} {names[n]}\n")
        print(f"{len(names)} names written to {NAMES_FILE}")
        return
    own = own_names()
    bare = [n for n in names if n not in own]
    qualified = [n for n in names if n in own]
    word = re.compile(r"(?<![\w:])(?:juce::)?(" + "|".join(sorted(bare, key=len, reverse=True)) + r")\b")
    pinned = re.compile(r"\bjuce::(" + "|".join(sorted(qualified, key=len, reverse=True)) + r")\b") if qualified else None
    macro = re.compile(r"\bJUCE_[A-Z_0-9]+\b")
    usesJuce = re.compile(r"^\s*using namespace juce\s*;", re.M)
    bareBoth = re.compile(r"(?<![\w:])(?:juce::)?(" + "|".join(sorted(qualified, key=len, reverse=True)) + r")\b") if qualified else None
    strip = re.compile(r"R\"([^(\s]*)\([\s\S]*?\)\1\"|/\*[\s\S]*?\*/|//.*$|\"(?:[^\"\\\n]|\\.)*\"|^\s*#include.*$", re.M)
    per_file, per_module = {}, {}
    for folder in EVERY_FOLDERS:
        for path in sorted(sources(folder)):
            text = strip.sub("", open(path, encoding="utf-8", errors="replace").read())
            # kf's own names, written kf::X, aren't JUCE's.
            text = re.sub(r"\bkf::(\w+::)*\w+", "", text)
            # Where JUCE's namespace is used whole, a bare name of both is JUCE's.
            if usesJuce.search(text) and pinned:
                found = word.findall(text) + bareBoth.findall(text)
            else:
                found = word.findall(text) + (pinned.findall(text) if pinned else [])
            theirs = NOT_JUCES.get(path, set())
            found = [f for f in found if f not in theirs]
            macros = [m for m in macro.findall(text) if m not in theirs]
            n = len(found) + len(macros)
            if n:
                per_file[path] = n
            for f in found:
                per_module[names[f]] = per_module.get(names[f], 0) + 1
            per_module["JUCE_ macros"] = per_module.get("JUCE_ macros", 0) + len(macros)
    if "--files" in sys.argv:
        for path, n in sorted(per_file.items(), key=lambda kv: -kv[1]):
            print(f"{n:6}  {path}")
        return
    for module, n in sorted(per_module.items(), key=lambda kv: -kv[1]):
        print(f"{n:7}  {module}")
    for folder in EVERY_FOLDERS:
        files = [p for p in per_file if p.startswith(folder + "/")]
        print(f"{sum(per_file[p] for p in files):7}  in {folder}, {len(files)} files")
    print(f"{sum(per_file.values()):7}  JUCE in Kalibre, in {len(per_file)} files (stage 6 takes this to 0)")


def main():
    if "--everything" in sys.argv:
        everything()
        return
    if "--audio" in sys.argv:
        audio()
        return
    if "--ui" in sys.argv:
        ui()
        return
    per_file, edges = {}, {}
    for folder in FOLDERS:
        for path in sources(folder):
            per_file[path] = count(path)
            edges[path] = sum(count(path, True).values())

    if "--files" in sys.argv:
        ranked = sorted(per_file.items(), key=lambda kv: -sum(kv[1].values()))[:None if "--all" in sys.argv else 25]
        for path, c in ranked:
            print(f"{sum(c.values()):6}  {path}  " + ", ".join(f"{t} {n}" for t, n in c.items() if n))
        return

    print(f"{'folder':16}" + "".join(f"{t[:11]:>12}" for t in TYPES) + f"{'all':>8}{'edge':>8}{'to move':>9}")
    total = {t: 0 for t in TYPES}
    total_edge = 0
    for folder in FOLDERS:
        sums = {t: sum(c[t] for p, c in per_file.items() if p.startswith(folder + "/")) for t in TYPES}
        for t in TYPES:
            total[t] += sums[t]
        edge = sum(n for p, n in edges.items() if p.startswith(folder + "/"))
        total_edge += edge
        print(f"{folder:16}" + "".join(f"{sums[t]:12}" for t in TYPES) + f"{sum(sums.values()):8}{edge:8}{sum(sums.values()) - edge:9}")
    print(f"{'all':16}" + "".join(f"{total[t]:12}" for t in TYPES) + f"{sum(total.values()):8}{total_edge:8}{sum(total.values()) - total_edge:9}")


if __name__ == "__main__":
    main()
