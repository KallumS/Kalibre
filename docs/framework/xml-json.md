# XML, JSON and device state (`kf::XmlElement`, `kf::json`, `kf::ValueTree`, `kf::base64`)

**In one sentence:** how Kalibre writes and reads its settings, the
plug-in list, the window's layout, presets and its own devices' state, so
that everything saved before opens exactly as it did.

**Status:** Kalibre's own, no JUCE (0194, layers 5 and 6 of stage 3);
built and proved byte for byte against JUCE's `XmlElement`, `XmlDocument`,
`ValueTree`, `var`, `JSON`, `MemoryBlock`'s text and `Base64`. Every
built-in device saves and loads its state with them (layer 6's first move);
the app's own files move next, folder by folder.
**Code:** `Source/Framework/XmlElement.*`, `Source/Framework/Json.*`,
`Source/Framework/Tree.*`, `Source/Framework/Base64.*`, `serialiseDouble`
in `Source/Framework/Text.*`; where the engine's JUCE text meets kf's,
`Source/Engine/OwnTypes.h` ·
**Tests:** `Tests/Framework/TestXml.cpp`, `Tests/App/TestOwnXml.cpp`,
`Tests/App/TestOwnState.cpp` ·
**Decision:** 0194

## What it does

Kalibre keeps a lot of small files as text: its settings, the list of
plug-ins and what a scan found, the window's layout (the workspace),
presets, keys, crash reports and the editing file. Some of these are XML,
some JSON, and until now JUCE wrote and read them all. Its own built-in
devices also keep their state inside a song: most as XML wrapped in a few
bytes, three (the JSFX player, the Lua tools and the Gfx tools) as a
JUCE "ValueTree"'s bytes.

The rule for this layer was that nothing saved before may change: every
song, setting and preset opens as it did, and a file saved again comes out
the same, byte for byte. So these parts copy JUCE's choices exactly, even
the odd ones:

- **XML is written as JUCE wrote it**: the `<?xml ...?>` header and a
  blank line, `\r\n` line ends on every system, two spaces of indent, an
  element's attributes carried onto a new line once the line passes 60
  characters, every character outside plain ASCII written as a number
  (`&#233;` for é), and numbers as JUCE wrote them (`0.5`, `1.0`, `1.0e-6`).
- **XML is read as JUCE read it**: tag names compared ignoring case,
  attribute names not; comments and `<? ?>` skipped; text between elements
  kept unless it's only spaces; `\r\n` in text read as `\n`; and JUCE's
  leniencies kept (a closing tag's name isn't checked; an entity it doesn't
  know, like `&nbsp;`, is read as its name).
- **JSON is written as JUCE wrote it**: `\r\n` and two spaces, `"key": value`,
  keys in the order they were set, whole numbers as `2.0` when they were
  stored as fractions, control characters as `\u001f`. And read as JUCE
  read it: single quotes allowed, the text must start with `{` or `[`, a key
  given twice keeps its first place and its last value, and anything after
  the end is ignored.
- **A device's state** in JUCE's binary wrapper (a magic number, the
  length, the XML on one line, a 0), and the **ValueTree bytes** of the
  three devices (each property's kind, size and value, little end first),
  read and written the same.

The JSON values are Core's own (nlohmann's `ordered_json`, which keeps
keys in order as JUCE's objects did), so the app and the core share one
kind of JSON with no conversions.

## How to use it

```cpp
// XML: build, write, read.
kf::XmlElement root ("SETTINGS");
root.setAttribute ("gain", 0.5);                 // "0.5"
auto* t = root.createNewChildElement ("TRACK");
t->setAttribute ("name", "Bass");
root.writeTo (file);                             // a kf::File: whole or not at all
auto back = kf::parseXML (file);                 // nullptr if it isn't XML
for (auto* e : back->getChildWithTagNameIterator ("TRACK")) { ... }

// A device's state.
std::string bytes = kf::xml::toBinary (root);
auto state = kf::xml::fromBinary (data, size);   // nullptr if it isn't one

// ValueTree (the JSFX, Lua and Gfx devices).
kf::ValueTree tree ("jsfx");
tree.setProperty ("version", 1, nullptr);
std::string saved = tree.toBytes();
auto loaded = kf::ValueTree::readFromData (saved.data(), saved.size());
int version = loaded.getProperty ("version");    // 0 if it isn't there

// A block of bytes as text: JUCE's MemoryBlock way ("12.xyz…", in the
// Container's, Split's, Morph's and the drums' plug-in states) and standard
// base 64 (the JSFX devices' own data).
kf::String text = kf::base64::blockToText (bytes.data(), bytes.size());
std::string back;
bool ok = kf::base64::blockFromText (text, back);
kf::String b64 = kf::base64::toBase64 (bytes.data(), bytes.size());
kf::base64::fromBase64 (b64, back);              // false at the first bad letter

// JSON.
kf::json::Value v = kf::json::Value::object();
v["tempo"] = 120.0;
kf::String text = kf::json::toString (v);        // as JUCE's JSON::toString
kf::json::Value w = kf::json::parse (text);      // null if it isn't JSON
kf::String error;
bool ok = kf::json::parse (text, w, &error);     // "2:7: error: Expected ':'"
```

What JUCE's calls returned on a failure, these return too: `nullptr` for
XML that can't be read, an invalid tree, a null JSON value.

Unlike JUCE's, a `kf::ValueTree` is a value: copying one copies the tree,
and there are no listeners and no undo (the devices only build a tree to
save it and read one back).

## Threads

Any thread, one object at a time: none of these lock. They allocate, so
not on the audio thread (nothing there reads or writes files or state).

## Each system

The same on all three: the bytes don't depend on the system. Letters in
names (é, ß) are judged by the system's own letter test, as JUCE's were,
so a tag named `café` isn't read back on the Mac by either (the system says
é isn't a letter in its plain settings); nothing Kalibre writes has one.

## Switches and settings

None. The built-in devices use these (layer 6); the app's settings, plug-in
list, workspace and presets still use JUCE's until their folders move.

## Who uses it

Every built-in device's saved state: the Kalibre Synth, Sampler and
Trombolese, Hardware Insert, Container, Multiband, Stereo Split, X/Y Morph,
Kalibre Drums and Drum Pads (the plug-ins inside), every JSFX device and
every Lua and Gfx tool. While JUCE was here, its names and the host's
block were handed across in one place, `OwnTypesJuce.h` (`own`, `toJuce`,
`keepState`), from 0199 layer 7, piece 6, step 11 the tests' and tools'
only; it went with the tests' JUCE half in piece 9.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A setting or the plug-in list comes back empty | The file isn't XML any more (cut short, or edited by hand) | `parseXML` gives nothing for it, as JUCE's did; look at the file. The parity test spoils 24,000 files to check both give up in the same places |
| A device opens with its defaults | Its state isn't the wrapper or the tree bytes (another device's, or damaged) | `xml::fromBinary` and `ValueTree::readFromData` give nothing back; as JUCE's |
| A saved file differs from before by a byte | A change from JUCE's way slipped in | Run "xml (0194, layer 5)", "tree (0194, layer 5)" and "json (0194, layer 5)": they write random trees both ways and show the first difference |
| A device in a song opens with its defaults | Its state was saved by a newer Kalibre, or is damaged | Run "state (0194, layer 6)": every device saved, read by JUCE's own reader and loaded back |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/xml/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| XML written: header, indents, wrapping, escapes, numbers, every format option | "xml (0194, layer 5): trees made by chance, written…": 12,000 trees in random formats | passes | passes (byte for byte) |
| A device's XML state (copyXmlToBinary, getXmlFromBinary) | the same test: 4,000 states | passes | passes (byte for byte) |
| XML read: what JUCE wrote, and that damaged | "xml (0194, layer 5): what JUCE wrote…": 3,000 files, 24,000 spoilt (comments, CDATA, entities, cuts) | passes | passes (the same answer every time) |

| JSON read as JUCE's `var` read it: whole numbers, decimals, words, true and false, lists and objects as numbers, switches and words (`kf::json::toInt`, `toBool`, `toDouble`, `toText`, `has`, `property`) | "stage 6 (0199, layer 6): JSON is read as JUCE's var reads it: …": 20,000 objects by chance | passes | passes (an object as words is "" where JUCE's gives its address in memory; Kalibre never asks) |
| The workspace, the editing file, crash reports and bench.json written and read with kf (0199, layer 6) | "window: a key can be given to another command, …", "lower zone: the clip launcher is gone; …", "UAT 9 December: editing choices are read back …", "crash reports: " (3) | passes | passes |
| ValueTree bytes written and read, cut short | "tree (0194, layer 5)…": 3,000 trees, 15,769 cuts; every value read as int, int64, double, bool and text | passes | passes |
| JSON written in every spacing, places and encoding | "json (0194, layer 5)…": 9,000 values | passes | passes (byte for byte) |
| JSON read, and damaged, with JUCE's error messages | the same test: 18,000 spoilt texts | passes | passes |
| Bytes as text, both of JUCE's ways, and spoilt | "base64 (0194, layer 6)…": 4,000 blocks | passes | passes (the same text, the same bytes back) |

The XML, tree, JSON and base 64 tests keep JUCE's answers (0199 layer 7,
piece 8): each case is made from its own seed by one piece of code for
either side (`KfXml` and `JuceXml`, `KfTrees` and `JuceTrees`), its answers
a line, JUCE's kept as fingerprints in `Tests/App/References/xml/`, asked
live too until JUCE's fetch went (piece 9). Each passes with JUCE not asked, and fails
with Kalibre's side broken: `>` written bare (2,660 trees and 768
documents differ), an int64's last bit wrong (2,087 trees), a tab written
as `\u0009` (115 values), two letters of the base 64 table swapped (2,206
blocks). JUCE's own JSON reader takes "-+3" on Windows its own way (its
characters are unsigned there); the answers kept are the Mac's, which
Kalibre gives on every system.
| Every built-in device's state: its form, each value's kind, loaded back | "state (0194, layer 6)…": the instruments, Hardware Insert, Container, Multiband, Stereo Split, X/Y Morph (with a synth inside), the drums with a synth on a pad, 18 JSFX devices and every Lua and Gfx tool; written first against JUCE's code, then run on kf's | passes | passes (byte for byte) |
| A DTD's own entities (`<!ENTITY x "...">`) | not checked | JUCE expanded them | not here: no file Kalibre reads has one |
| Text cut inside a character (damaged state) | left out of the tree test | JUCE reads past the end of its own memory there | kf reads the bytes it has |

JSON as JUCE's var reads it: JUCE's answers kept since 20 December
(`Tests/App/References/network/json.txt`: each name as a whole number, a
switch, a number and words, and whether it's there). A list's words are
left out, as an object's are: JUCE's var counts a list as an object.

## Measures

None yet: these are read and written when a file is opened or saved, not
while playing. Layer 6 times opening the plug-in list and a big song
before and after.

## History

- 12 December 2026, Build 0 (local): written and proved against JUCE's on
  this Mac (0194, layer 5). Found on the way: JUCE keeps a property's old
  value when the new one counts as equal (0.0 doesn't replace -0.0), which
  kf now does too.
- 12 December 2026, Build 0 (local): layer 6's first move. `kf::base64`
  added (JUCE's `MemoryBlock` text and `Base64`, proved on 4,000 blocks);
  every built-in device's state written and read with kf, proved by a test
  written first against JUCE's code: the same bytes.
- 15 December 2026, Build 0 (local): `kf::json::toInt`, `toBool`,
  `toDouble`, `toText`, `has` and `property`, reading values as JUCE's `var`
  read them (0199, layer 6, piece 5); the workspace, the editing file, macOS's
  crash reports and KalibreBench's `bench.json` moved onto kf::json.
- 21 December 2026 (0201): `Base64.cpp` written again for Kalibre, from
  the two forms it reads and writes, not after JUCE's code; its test and
  the container's and JSFX's state tests pass unchanged.
- 21 December 2026 (0201): `Json.cpp` written again for Kalibre (a writer
  and a reader of its own shape, not after JUCE's code); the same bytes and
  answers (its tests and the presets, keys, workspace and state tests pass
  unchanged).
- 21 December 2026 (0201): `XmlElement.cpp` written again for Kalibre (a
  writer and a reader of its own shape, not after JUCE's code); the same bytes
  and answers: 4,000 trees, 3,000 documents and their 24,000 spoilt copies
  read as before, and every test of what saves XML passes unchanged.
