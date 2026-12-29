# Files and folders (`kf::File`)

**In one sentence:** a file or folder on the disk, and everything Kalibre
does with one (read it, write it whole, list a folder, move, copy, delete,
put in the Trash, show in the Finder), the way JUCE's `File` did it.

**Status:** Kalibre's own, no JUCE (0194, layer 3 of stage 3); built and
proved against JUCE's `File`; no file uses it yet (layer 6 moves them
over, folder by folder).
**Code:** `Source/Framework/Files.*` · **Tests:** `Tests/Framework/TestFiles.cpp`,
`Tests/App/TestOwnFiles.cpp` · **Decision:** 0194

## What it does

A `kf::File` is a path, kept as JUCE's `File` keeps one: absolute, with the
system's separators, with no "." or ".." in it and no separator at the end.
It's made from text by JUCE's rules: "~" is the home folder, a relative
path is taken from the working folder. Two paths are the same if they
differ only in letter case on the Mac and Windows, but not on Linux, as
with JUCE.

Its calls are the ones Kalibre used from JUCE's `File`, under the same
names and with the same answers. It's built on `std::filesystem`, plus each
system's own calls wherever JUCE used those:

- **Writing a file whole** (`replaceWithText`, `replaceWithData`) writes a
  hidden file beside it (".name_temp1a2b3c4d"), then swaps it in, as
  JUCE's does. A crash halfway never leaves half a song: the old one is
  still there. Unlike JUCE's, a write that fails partway (a full disk) is
  thrown away and the old file kept; JUCE's swapped in what it had. It's put
  onto the disk itself before the swap (0220), so a power cut just after
  leaves one of the two whole.
- **A file too big to hold is made the same way** (0246): `hiddenSibling` is
  a name for it beside the one it's to be, and `swapInto` puts it in place.
  Delete it if it isn't finished.
- **Text is written as JUCE writes it:** UTF-8, with each line break
  "\r\n" unless asked for "\n" or none, or UTF-16 with its mark when
  asked. **It's read as JUCE reads it:** a UTF-16 or UTF-8 mark is
  understood, bytes that aren't UTF-8 are read as Windows' code page
  (cp1252), and reading stops at a zero byte.
- **Listing a folder** (`findChildFiles`) follows JUCE's rules for
  wildcards: "*.wav;*.aif" is two of them, and "?" stands for one letter.
  A single wildcard in one folder goes through the system's own match, as
  JUCE's did: the C library's `fnmatch` on the Mac and Linux, where "?" is
  one byte and only A-Z ignore case. Otherwise every name is matched by
  JUCE's own rules. Hidden files are the ones each system hides: the Mac's
  own flag, a dot first on Linux, the hidden attribute on Windows. Names
  are given as the Mac's Finder spells them (accents composed).
- **Move to Trash** uses NSFileManager on the Mac, the shell's recycle bin
  on Windows, and GIO on Linux. **Show in the Finder** (File Explorer, the
  file manager) uses NSWorkspace, `SHOpenFolderAndSelectItems` and
  `xdg-open`.
- **The system's places** (home, Documents, Music, the temporary folder,
  Kalibre's own program) are where JUCE says, on each system. Kalibre's
  own files are still found through `kf::folders` (0191), never these.

## How to use it

```cpp
kf::File song ("~/Music/Kalibre/Demo.kalibre");
if (! song.replaceWithText (text))              // swapped in whole, or not at all
    ui::message ("Couldn't save " + song.getFileName());
auto loops = folder.findChildFiles (kf::File::findFiles, true, "*.wav;*.aif");
auto copy = song.getNonexistentSibling();       // "Demo (2).kalibre"
song.moveToTrash();
```

Every call returns something sensible for any input: a file that isn't
there has size 0 and reads as empty text, a path made from nothing is
empty and `exists()` is false. Calls that can fail say so: `true` or
`false`, or a `kf::Result` with the system's words for why.

### Walking a big folder

`findChildFiles` with a `FollowSymlinks` and a function walks a folder as
JUCE's `RangedDirectoryIterator` did, without making a list first: each
one found comes with what the system's listing says of it (folder or file,
hidden, size, modified time), a folder before what's in it, until the
function returns `false`. The library scan walks the musician's sample
folders with it:

```cpp
folder.findChildFiles (kf::File::findFiles, true, "*.wav;*.mid", kf::File::FollowSymlinks::noCycles,
                       [&] (const kf::File::Found& f) { add (f.file, f.size, f.modified); return ! stopping(); });
```

`noCycles` is JUCE's rule for links: every folder gone into is remembered
by the path it was reached by, and a link to a folder is gone into only if
what it points to isn't one of those, so a link back up the tree is seen
but not walked again. The modified time is the listing's, as JUCE's was:
whole seconds on the Mac and Linux, so the library's index doesn't change.
`getLinkedTarget` is what a link points to, as JUCE's says it.
`findFileSystemRoots` is the disk's roots: "/" on the Mac and Linux, each
drive on Windows, sorted as JUCE sorted them.

### Taking JUCE's, while the views are JUCE's

A call that takes a `kf::File` also takes another program's file type as
it is (JUCE's `File`, while Kalibre's views were still JUCE's, layer 6 of
0194): kf::File has a constructor for any file type that gives its path as
`getFullPathName()`. An empty one is an empty kf::File. A file handed to
JUCE was converted where it went (`toJuce` in `OwnTypesJuce.h`, from 0199
layer 7, piece 6, step 11 the tests' and tools' only, until piece 9 deleted
the tests' JUCE half). Tested by "files: another
program's file…".

## Threads

Any thread but the audio thread: every call may touch the disk or make a
string. Two threads writing the same file at once is the same race it was
with JUCE's; Kalibre's own files are written on the message thread.

## Each system

The same code on all three, except where JUCE used the system's own calls
(trash, reveal, hidden files, times, the system's places, the native
wildcard), which are in `#if` blocks in `Files.cpp`. The Mac links
Foundation and AppKit, reached from C++ through `objc_msgSend`; Windows
links `shell32`; Linux opens GIO when it's first needed, so Kalibre runs
without it (the Trash then says no).

Times are kept to the millisecond on all three. Linux's were whole seconds,
as JUCE's are, until 0246: an autosave written in the same second as the
song's save looked no newer than it, so it wasn't offered after a crash.

## Switches and settings

None, as with `kf::String`: a file moved over uses `kf::File` for good,
after the proof below.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A file named ".something_temp…" left in a folder | Kalibre stopped between writing the new file and swapping it in (or the disk was full) | The real file next to it is the old one, whole; the hidden one can be deleted |
| A save says it couldn't write, but the folder exists | The file is open in another program (Windows), or the folder can't be written | Close the other program; check the folder's permissions. The swap is tried five times over half a second |
| A search for "?.wav" finds "é.wav" on one system but not another | One folder with one wildcard uses the system's own match, which counts "é" as two bytes, as JUCE's did | Expected, and the same as before; use "*" for names with accents |
| Move to Trash does nothing on Linux | GIO (libgio-2.0) isn't installed | Install GLib's GIO, or delete the file |
| Show in File Manager opens a web browser on Linux | `xdg-open` isn't there, so JUCE's fallbacks are tried (x-www-browser, firefox…) | Install xdg-utils |

`kf::File` writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/files/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Paths made, cut and compared: names, extensions, parents, children, siblings, relative paths, legal names, hashes | "files (0194, layer 3): kf::File makes, cuts and compares paths as JUCE's File does, on 20,000 made by chance" (accents composed and not, emoji, "." and "..", doubled separators, "~") | passes | passes: no differences |
| A folder seen, listed and searched: exists, size, time, hidden, links, every kind of search with and without subfolders, the next free name | "files (0194, layer 3): a folder tree made by chance is seen, listed and searched as JUCE sees it" (3,432 searches, 11 wildcards including accents) | passes | passes: no differences |
| Text and bytes written and read back, byte for byte: line breaks, UTF-16, marks, appended text, broken bytes, cp1252, lines | "files (0194, layer 3): text and bytes written and read back as JUCE's, byte for byte" (3,000 texts) | passes | passes: no differences; no temporary file left |
| Files made, moved, copied, deleted, written and appended, in twin folders | "files (0194, layer 3): twin trees changed by chance, one by JUCE's calls, one by Kalibre's, end the same" (1,500 changes) | passes | passes: the same answers and the same trees |
| The system's places and the working folder | "files (0194, layer 3): the system's places are where JUCE says" | passes | passes |
| A folder walked, links and loops of links among them; what a link points to | "stage 6 (0199, layer 6): a folder is walked as JUCE's RangedDirectoryIterator walks it, in its order, links and loops of links among them, on 40 trees made by chance (the library scan)" (1,440 walks: three wildcards, with and without subfolders, files, folders or both, links followed or not; links absolute, relative and broken, to folders above and beside; accented and hidden names; random file times) | passes | passes: no differences (Windows: no links made, as making one needs the system's permission) |
| The disk's roots | "stage 6 (0199, layer 6): the disk's roots are JUCE's findFileSystemRoots, in its order (the patch search's drives on Windows)" | passes | passes |
| Move to Trash | "files: Move to Trash takes it away…" (on CI only: never the musician's own Trash) | — | to be seen on CI |
| A write that fails partway | (by reading the code: JUCE's doesn't check) | swaps in what it had | better: the old file kept |

The roots and the walks are this computer's own, so they can't be kept
(and the order a folder lists in is the disk's: on Linux it differs from
machine to machine). They asked JUCE while it was here (0199 layer 7, piece 8),
and on every system check Kalibre's answers against the disk itself: the
roots are folders there, none twice, "/" first off Windows; each found is
in the tree, once where no link is followed, a file's size its size, hidden
as its name says (off Windows), and every one in the folder is found. The
test makes its links with `std::filesystem` (kf makes none).

On the way, three things JUCE does that Kalibre's now does too: empty text
written makes the file but not its folder, and fails on a folder; a copy
onto something already there fails, rather than copying into it; and one
wildcard in one folder uses the C library's byte-by-byte match.

The parity test copies a folder only somewhere other than inside itself:
JUCE's, on the Mac, copies a folder into its own subfolder again and again
until the path is too long.

Not copied from JUCE: on Windows, its `getLinkedTarget` also opened a
shortcut (.lnk) file through COM; Kalibre's says what a shortcut points to
only for the system's own links. Nothing in Kalibre asks a shortcut. And
`FollowSymlinks::yes` never goes into a folder it's already inside, where
JUCE's went round until the path was too long; Kalibre uses `noCycles`.

Since piece 8 of layer 7 (20 December), JUCE's answers to the paths, the
tree, the texts and the twin trees are kept (`Tests/App/References/files/`),
a fingerprint a case, a file per system but for the texts (paths and
separators, letter case in names, hidden files and the Mac's disk, where
"x.wav" and "X.WAV" are one file, are each system's). Places are relative
to the scratch folder, and a path from the home folder is asked from a
made-up home of the same shape ("/Users/someone"), so the answers are any
computer's; that "~/" is the home folder is checked on Kalibre's own.
The tree is made by Kalibre's calls (by JUCE's before). When each file was
made is this computer's own: checked against the disk (`stat`, off
Windows) and to be just now (and against JUCE's while it was here); so are
the system's places, which must be whole paths, there where they must be
(the home folder, the temporary folder, the program itself).

## Measures

Not yet: a speed measure comes when files use it (layer 6). Most of the
work is the disk's, not the type's.

## History

- 12 December 2026: built and proved against JUCE's `File` (0194, layer 3).
- 12 December 2026, Build 0 (local): takes JUCE's File where kf's is asked for (layer 6).
- 15 December 2026: the engine's files are kf::File (recordings, renders, samples, JSFX, CLAP and VST3 bundles, a helper's crash report), with nothing added to kf::File: it already answered every call they make as JUCE's does (0199, layer 6). JUCE's are left only where a JUCE class takes or gives one (a plug-in description, a file dropped on a JUCE editor).
- 17 December 2026: Windows' Common Files folder (`windowsProgramFilesCommon`), where VST3s go, for the VST3 host's list of folders; the places test compares it with JUCE's on Windows (0199 layer 7, piece 5c).
- 16 December 2026: the walk with what the listing says of each (`findChildFiles` with `FollowSymlinks`), `getLinkedTarget` and `findFileSystemRoots`, as JUCE's, for the app's files: the library scan, the patch search's drives (0199, layer 6).
- 18 December 2026: `File::descriptionOfSizeInBytes`, JUCE's size in words
  ("1 byte", "2.0 KB"), for the drawn Open and Save panel (layer 7).
- 21 December 2026 (0201): `Files.cpp` written again for Kalibre, not after
  JUCE's code: the same paths, listings, bytes and places (20,000 paths, the
  trees made by chance, the text and bytes, the twin trees, the library
  scan's walk, all passing unchanged). The plain `findChildFiles` is now the
  walk that follows links, collected: one walk where there were two alike.
- 29 December 2026 (0246): `hiddenSibling` and `swapInto`, for exports.
