# Text (`kf::String`)

**In one sentence:** the text everything in Kalibre is written in (track
names, file names, plug-in names, the words on screen), held the way
Kalibre's core holds it, so no text is converted where the two meet.

**Status:** Kalibre's own, no JUCE (0194, layer 2 of stage 3); built and
proved against JUCE's `String`; no file uses it yet (layer 6 moves them
over, folder by folder).
**Code:** `Source/Framework/Text.*` · **Tests:** `Tests/Framework/TestText.cpp`,
`Tests/App/TestText.cpp` · **Decision:** 0194

## What it does

Kalibre's core (`Source/Core`: songs, notes, tempo, the edit rules) has
always kept its text as plain UTF-8 in a `std::string`. The engine and the
window used JUCE's `String`, so every time text crossed between them it was
copied and converted: 266 `toStdString` calls in the app and engine, and
139 `String::fromUTF8` calls going the other way.

`kf::String` holds the same UTF-8 bytes in a `std::string`. Where Core asks
for a `const std::string&`, a `kf::String` is one (nothing copied); a
`std::string` from Core becomes a `kf::String` by being moved in. Its
calls are the ones Kalibre used from JUCE's `String`, with the same names
and the same answers, so moving a file over is mostly changing the type.

The same answers means:

- **Characters, not bytes.** `length()`, `substring`, `indexOf` and the
  rest count characters (Unicode code points), as JUCE's do. "été" is 3
  long, though it's 5 bytes.
- **Broken bytes read as U+FFFD,** the replacement character, by JUCE's
  rules (where a broken sequence ends and the next character starts).
  JUCE's `String` replaces them when it's made; `kf::String` keeps the
  bytes it was given (they may be Core's) and reads them the same way, so
  every answer is the same. Two texts that differ only in which broken bytes
  they hold are equal, as they'd be in JUCE.
- **Case, spaces, letters and digits come from the C library** (`towupper`,
  `towlower`, `iswspace`, `iswdigit`, `iswalnum`), as JUCE's do, so a
  case-insensitive search gives the same answer JUCE's would on the same
  system.
- **Numbers** are read as JUCE reads them (whole numbers with the C
  library's `atoi`; decimals by JUCE's rules: up to 18 figures, "nan",
  "inf", read in the C locale whatever the machine's language) and written
  as JUCE writes them ("%g" with no places, fixed with places).

## How to use it

```cpp
kf::String name (track.name);                 // Core's std::string, copied once; std::move it to copy nothing
core::setName (song, name);                    // a const std::string& to Core, nothing copied
if (name.containsIgnoreCase ("strings")) ...
auto stem = file.upToLastOccurrenceOf (".", false, false);
auto n = kf::String ("Track ") + kf::String (12); // "Track 12"
double v = kf::String ("1.5e3").getDoubleValue(); // 1500
```

Every call returns something sensible for any input: an index past the end
is cut to the end, a search that finds nothing returns -1 (or the whole
text, or nothing, as JUCE's does for that call), a number that isn't one
reads as 0.

`characters()` gives the text as code points (`std::u32string`), and
`fromCharacters` makes it back, for code that walks characters itself.

### Taking JUCE's, while the views are JUCE's

While Kalibre's views are still JUCE's (layer 6 of 0194), a call that takes
a `kf::String` also takes JUCE's `String` as it is: kf::String has a
constructor for any text type that gives its UTF-8 as `toStdString()`, so
nothing in the framework names JUCE. Only that way: text handed to JUCE (a
label, a menu) is converted where it goes, with `toJuce` from
`Tests/App/JuceSide/OwnTypesJuce.h` (the tests' JUCE half, out of the app since 0199 layer 7, piece 8, step e) (since 0199 layer 7, piece 6, step 11 only
JUCE's half of the views, the tests and the tools include it; Kalibre's
own files hand JUCE nothing). Tested by "text: another program's text…".

`<<` appends as JUCE's does: text, a character, any whole number, a float
or double written as `String (n)` writes it, and another program's text;
`bool` is refused, as JUCE refuses it. Tested by "text: << builds a
message…" and, side by side with JUCE's, "text (0194, layer 6): <<…".

JUCE's text added to kf's, on either side, gives kf's (tested by "text:
another program's text added to kf's…"), so a message built from both is
Kalibre's own.

`kf::join (parts, separator)` is JUCE's `StringArray::joinIntoString`, for
a `std::vector<kf::String>` (kf has no StringArray of its own: a vector
does). The rest of what the engine used of `StringArray` is beside it, each
as JUCE's: `fromTokens` (with break and quote characters, or at spaces),
`fromLines`, `indexOf`, `contains`, `addIfNotAlreadyThere`,
`removeDuplicates`, `removeEmptyStrings`, `removeString`, `sort` (with or
without case) and `sortNatural`.

```cpp
auto parts = kf::fromTokens (paths, ";", "");          // JUCE's StringArray::fromTokens
if (kf::indexOf (names, said.trim(), true) >= 0) ...   // case ignored, as JUCE's indexOf (s, true)
kf::removeDuplicates (wildcards, false);
```

`copyToUTF8 (buffer, size)` is JUCE's: whole characters (a broken one as
U+FFFD), to the first 0, while they and a closing 0 fit, then the 0; it
returns the bytes written, the 0 among them, or with no buffer the bytes
needed. It allocates nothing, for code that may not (a plug-in's helper
keeping a crash's details).

`copyToUTF16 (buffer, size)` is JUCE's too, for the Windows calls that take
UTF-16 (`wchar_t`): a character past U+FFFF as its two halves, whole
characters while they and a closing 0 fit in `size` bytes, then the 0; it
returns the bytes written, the 0's two among them, or with no buffer the
bytes needed and two more. Windows' crash reports keep their folders with
it.

## Threads

Any thread may use its own `kf::String`s. Not for the audio thread: almost
every call makes a new string, which allocates. (JUCE's allocates too.)

## Each system

The same code on all three. What differs is what the C library calls a
letter or a space outside plain English: on the Mac, `towupper` in the C
locale changes only A-Z; on Linux and Windows it may change more. JUCE's
`String` used the same calls, so Kalibre's text behaves on each system as
it did.

## Switches and settings

None. Unlike stages 1 and 2's parts there's no switch: a file moved over
uses `kf::String` for good, after the proof below.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A name cut in the middle of a letter, or a "?" diamond (�) where an accented letter was | Text cut by bytes, not characters: code using `toStdString().substr` in place of `substring` | Use `substring` (characters); the parity test shows any call that differs from JUCE's |
| A search that ignores case finds "e" but not "É" | The C library's rules in the C locale (the Mac's change only A-Z), as JUCE's did | Expected, and the same as before; a search that must fold every letter needs its own rule |
| A number reads as 0 | It doesn't start with one (after spaces and a sign), as with JUCE's | Trim or cut to the number first |

`kf::String` writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/text/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every call Kalibre uses: counting, comparing (and natural order), searching, cutting, trimming, case, replacing, quoting, padding, reading numbers, joining | "text (0194, layer 2): kf::String answers every call Kalibre uses as JUCE's String does" (20,000 strings made by chance: accents, emoji, Greek, unusual spaces, broken bytes, number-like text; about 80 calls each; JUCE's answers kept in `Tests/App/References/text/`, piece 8) | passes | passes: no differences (with JUCE not asked too; 185 rounds differ with `trimEnd` broken) |
| Numbers written and read back | "text (0194, layer 2): numbers written as JUCE writes them" (20,000 numbers, every number of places, fixed and scientific; JUCE's answers kept, piece 8) | passes | passes, but one difference on purpose: JUCE stops writing at 48 characters (1.8e308 with places comes out cut short); Kalibre's writes it whole |
| A number with many decimals: 48 characters at most, the rest left off (JUCE's stream has that much room: 1.0e300 to 17 places is its first 48) | "text: a number written with many decimals stops at 48 characters, as JUCE's does (its stream's room)" | 48 characters | the same (since 20 December; before, the whole number) |
| Half a character joined to its other half | "text: half a character joined to the other half…" | two U+FFFD | the same |
| A list of text: `fromTokens`, `fromLines`, `indexOf`, `contains`, `addIfNotAlreadyThere`, `removeDuplicates`, `removeEmptyStrings`, `removeString`, `sort`, `sortNatural` | "stage 6 (0199, layer 6): a list of text is cut, searched, cleaned and sorted as JUCE's StringArray does, on 20,000 made by chance" (accents, emoji, broken bytes, quotes, line breaks; every break and quote set the engine uses) | passes | passes: no differences |
| `copyToUTF8` into a buffer of any size | "stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF8 copies it, on 20,000 made by chance" (sizes from 0 to 2 past what's needed, a 0 inside sometimes; the bytes and the count compared) | passes | passes: no differences |
| `copyToUTF16` into a buffer of any size | "stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF16 copies it, on 20,000 made by chance" (emoji and other characters past U+FFFF among them; sizes from 0 to 4 past what's needed; the bytes and the count compared) | passes | passes: no differences |
| Core's text handed over without a copy | "text: a kf::String is Core's std::string, nothing copied or changed" | (JUCE's converts) | better: no copy |

The lists' and copies' tests keep JUCE's answers (0199 layer 7, piece 8),
in `Tests/App/References/text-files/`, a fingerprint for each of their
60,000 cases. Kalibre's `String` keeps bytes that aren't whole UTF-8 as
they came, where JUCE's writes each broken piece as U+FFFD, so the lists'
answers are written down the same way on both sides, each broken piece a
U+FFFD (`asCharacters` in the test), as the test always compared them
(before, Kalibre's answers were made JUCE's text first).

## Measures

Not yet: a speed measure comes when files use it (layer 6), against
JUCE's `String` on the same work. Plain-ASCII text (most of Kalibre's)
takes a fast path for length, `indexOf` and `startsWith`.

## History

- 14 December 2026: `getHexValue64`, as JUCE's (the plug-in list's file times, 0199 layer 4).
- 14 December 2026: `fromUTF16`, as JUCE's reads it (a VST3's names and versions, 0199 layer 4).
- 15 December 2026: the list calls (`fromTokens`, `fromLines`, `indexOf`, `contains`, `addIfNotAlreadyThere`, `removeDuplicates`, `removeEmptyStrings`, `removeString`, `sort`, `sortNatural`) and `copyToUTF8`, as JUCE's (the engine's text, 0199 layer 6).
- 16 December 2026: `copyToUTF16`, as JUCE's (Windows' crash reports, the app's text, 0199 layer 6).

- 12 December 2026: built and proved against JUCE's `String` (0194, layer 2).
- 12 December 2026, Build 0 (local): takes JUCE's String where kf's is asked for (layer 6).
- 12 December 2026, Build 0 (local): `<<` builds a message as JUCE's does (layer 6, the song files).
- 12 December 2026, Build 0 (local): `kf::join`, once private to `Files.cpp` (layer 6, the browser's patches).
- 12 December 2026, Build 0 (local): JUCE's text + kf's is kf's (layer 6, the Controller).
- 12 December 2026, Build 0 (local): `compare` and `compareIgnoreCase` work on the bytes when both texts are plain ASCII, with the same answers, instead of copying both into characters first: a map keyed by text (`kf::audio::Metadata`) filled 8 times faster (0195, layer 3).
- 20 December 2026, Build 0 (local): a number written with decimals stops at 48 characters, as JUCE's does (its stream's room): found when the settings files' readings of 1.0e300 were first held to JUCE's kept ones (0199 layer 7, piece 8).
