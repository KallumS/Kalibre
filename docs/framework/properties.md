# The settings file (`kf::PropertiesFile`)

**In one sentence:** the small file where Kalibre remembers how its window
was left (the lower zone's height, the browser, the theme, Text Size, the
top bar's hidden items, the export ticks), written and read exactly as
JUCE's `PropertiesFile` did, so the musician's own settings carry over.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its sixth piece); proved
against JUCE's `PropertiesFile` to the byte; the main window's settings
(`MainView`, `Kalibre.settings`) use it in place of JUCE's
`ApplicationProperties`.
**Code:** `Source/Framework/Properties.h`, `Properties.cpp`, the file's
place in `Source/Framework/Folders.cpp` (`kf::folders::settingsFile`) ·
**Tests:** the four "stage 6 (0199, layer 6): …settings…" tests in
`Tests/App/TestOwnLeftovers.cpp` · **Decision:** 0199

## What it does

A settings file is a list of names and values, kept as text. Kalibre has
one of its own, `Kalibre.settings`:

| | Where |
| --- | --- |
| The Mac | `~/Library/Application Support/Kalibre/Kalibre.settings` |
| Windows | `%APPDATA%\Kalibre\Kalibre.settings` |
| Linux | `~/Kalibre/Kalibre.settings` (not `~/.config/Kalibre`, where Kalibre's other files are: where JUCE always put it) |
| Moved (`KALIBRE_FOLDERS`, the tests and the benchmark) | `<folder>/Support/Kalibre.settings` |

The file is XML, as JUCE wrote it:

```xml
<?xml version="1.0" encoding="UTF-8"?>

<PROPERTIES>
  <VALUE name="lowerHeight" val="320"/>
  <VALUE name="textSize" val="1.25"/>
</PROPERTIES>
```

Kalibre's own is JUCE's to the byte: the same header and lines (`\r\n`),
the same order (each name where it was first set or read), the same
escaping, a value that is itself XML kept as an element (and read back on
one line), whole numbers as they are, a yes or no as `1` or `0`, a number
with a point as JUCE's variant wrote it (`1.25`, `3.0`, `1.0e-7`). It's
read as JUCE read it: names told apart by case, a value read as a number
the way JUCE's `String` reads one (`" 12abc"` is 12), yes is anything that
reads as a number other than 0 (`"true"` is no, as with JUCE), a file that
isn't XML or isn't `<PROPERTIES>` treated as empty, a name given twice
taking the second value in the first's place, UTF-8 with or without its
mark and UTF-16.

It replaced JUCE's `ApplicationProperties` and `PropertiesFile` (3 uses,
all in `MainView.cpp`).

## How to use it

```cpp
kf::PropertiesFile s (kf::File ("/path/Kalibre.settings"));   // read now
const int height = s.getIntValue ("lowerHeight", 320);         // the default when it isn't there
s.setValue ("lowerHeight", 300);                               // saved 3 s later, or:
s.saveIfNeeded();                                              // now, if anything changed
```

- `getValue`, `getIntValue`, `getDoubleValue`, `getBoolValue`,
  `containsKey`: the default when the name isn't there.
- `setValue` with text, a whole number, a yes or no, or a number with a
  point; `removeValue`, `clear`. A value set to what it already was isn't
  a change: nothing to save, no change message.
- `save` (false when the file can't be written: its folder is made first),
  `saveIfNeeded`, `needsToBeSaved`, `reload`, `isValidFile` (false when it
  was there but couldn't be read). Going, it saves what's changed.
- `Options`: `millisecondsBeforeSaving` (3000, as JUCE's: saved that long
  after a change; 0 at once; below 0 only when asked), `doNotSave`,
  `ignoreCaseOfKeyNames`.
- A `kf::ChangeBroadcaster`: its listeners are told of each change, folded
  into one, as JUCE's.

Kalibre's window reads its file when it opens and saves and lets go of it
when it closes, as it did with JUCE's (`MainView.cpp`, `settings()`).

## Threads

Its values may be read and set from any thread, under its lock (as JUCE's).
Its save timer runs on the message thread. Not for the audio thread: it
makes text and writes files.

## Each system

The same file on all three; only its place differs (above). Written whole
through `kf::File::replaceWithData` (a file beside it, then put in its
place), as JUCE's.

## Switches and settings

None: Kalibre's own once moved, as with `kf::String` (0194), after the
proof below.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Kalibre opens with the window as it was first made (no browser, the first theme, the lower zone's height reset) | The file couldn't be read (spoilt, or not XML), so it's treated as empty, as JUCE did; or it's somewhere else | Look at the file (above); `isValidFile()` is false for a spoilt one. It's written again, whole, when Kalibre closes |
| A setting doesn't stick after Kalibre is ended by force | Settings are saved as the window closes; a change made seconds before a crash may not be in the file yet | Expected, as with JUCE's (it saved 3 s after a change, and as it closed) |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/leftovers/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The file's bytes, on settings made by chance (names and values with the XML's own marks, controls, accents, other scripts, numbers of every kind, values that look like XML), saved and saved again | "stage 6 (0199, layer 6): a settings file Kalibre writes is JUCE's PropertiesFile's to the byte…" (300 rounds) | the yardstick | passes: the same bytes |
| Each read by the other: the same names, values, numbers, yes or no, doubles | the same test | passes | passes |
| A file that won't read (empty, not XML, cut short, another tag), names missing or given twice, a value as an element or as text, case, UTF-8's mark, UTF-16, entities | "…a settings file that won't read is empty as JUCE's is; odd ones…" (13 files) | the yardstick | passes |
| Saved 3 s after a change, when asked, as it goes, at once; a value set to what it was isn't a change; change messages | "…a settings change is saved 3 seconds later as JUCE's is…" | passes | passes |
| Kalibre's window reading an older Kalibre's file (written by JUCE's, with a name it doesn't know) and writing one JUCE's reads the same | "…Kalibre's window reads an older Kalibre's settings file…" | passes | passes: the unknown name kept, in its place |
| The file for every user (`/Library/Application Support/Kalibre/…`), JUCE's fallback | not read | read, never written by Kalibre | not read: no Kalibre wrote one |
| JUCE's binary formats | not used | never chosen by Kalibre | neither read nor written |

Since piece 8 of layer 7 (20 December), JUCE's PropertiesFile is asked
only while JUCE is here: what it wrote and read is kept in
`Tests/App/References/leftovers/` (`settings-files.txt`, a fingerprint a
line for each of the 300 rounds' values, bytes and readings;
`odd-settings.txt` and `timed-settings.txt` whole), and Kalibre's is held
to them on every system. The changes made by chance are drawn once, in
the test's own types, and made to each side. An older Kalibre's file is
written by Kalibre's own now (it writes JUCE's bytes, above), and read
back by JUCE's too while it's here.

## Measures

None: it's read once as the window opens and written once as it closes.

## History

- 15 December 2026 (0199, layer 6, piece 6): made, proved against JUCE's
  `PropertiesFile` and used for `Kalibre.settings` in place of JUCE's
  `ApplicationProperties`.
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept; the readings found `kf::String`'s numbers of more than 48 characters (`text.md`).
- 21 December 2026 (0201): `Properties.cpp` written again for Kalibre, not
  after JUCE's code; the same bytes (its tests and the window's, workspace's
  and theme's pass unchanged).
