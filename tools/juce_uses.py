#!/usr/bin/env python3
"""Counts JUCE's foundation types in Kalibre's code, folder by folder (stage 3, 0194).

    python3 tools/juce_uses.py            # a table: each folder, each type
    python3 tools/juce_uses.py --files    # the 25 files with the most, and their counts
    python3 tools/juce_uses.py --audio    # JUCE's audio-file classes, file by file (stage 4, 0195)
    python3 tools/juce_uses.py --ui       # JUCE's window side, by kind and file by file (stage 5b, 0197)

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


def main():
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
