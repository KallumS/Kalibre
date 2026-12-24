# Kalibre's drawn Open and Save panel (`kf::ui::FileBrowser`, `kf::ui::FileChooserBox`)

**In one sentence:** on a Linux computer with neither kdialog nor zenity to show the desktop's own Open or Save panel, Kalibre draws one itself, the one JUCE drew then, so choosing a file always works.

**Status:** Kalibre's own since 18 December 2026 (0199 layer 7, piece 6, step 3), in place of JUCE's `FileBrowserComponent` and `FileChooserDialogBox`.
**Code:** `Source/Framework/FileBrowser.h/.cpp`; the look in `Source/Framework/Controls.*` (`Look::drawFileBrowserRow` and the rest) and `Source/App/Theme.*`; shown by `uikf::showDrawnFilePanel` in `Source/App/Uikf.cpp` · **Tests:** `Tests/App/TestOwnFilePanels.cpp`, `Tests/App/TestJuceGone.cpp` · **Decision:** 0199 (stage 6, layer 7)

## What it does

Every Open and Save panel Kalibre asks for is the system's own (the Mac's,
Windows', the desktop's kdialog or zenity on Linux; [ui.md](ui.md)). On a
Linux computer with neither program, JUCE drew its own browser; now
Kalibre does, behaving as JUCE's did:

- **At the top:** the folder's path, in a box that can be typed into (a
  path typed there goes to it, or to the nearest folder of it that's
  there) or opened to choose a place: JUCE's places (`/`, Home folder,
  Desktop on Linux) and each folder been to; and a button up a folder.
- **The list:** the folder's folders and files, sorted as JUCE sorted them
  (numbers in names in order, case ignored; folders first on Windows),
  only the files the panel can choose, no hidden ones until Ctrl+H; for a
  file its size ("2.0 KB") and when it changed ("18 Dec '26 13:09") when
  the list's wide enough.
- **A click** chooses a row; its name goes in the box at the bottom
  ("file:"); several with Shift or Ctrl when several can be chosen. **A
  double-click** (or Return) on a folder goes into it, on a file chooses it.
- **The name box:** typed into when saving (or opening one file); Return
  there with a path ("Sub/take.wav", "../Other") goes where it says.
- **The box around it:** the title at the top, Open, Save or Choose
  (Return) and Cancel (Escape) at the bottom right, Open greyed until
  there's something to choose, and when saving, New Folder at the left and
  a question before a file is written over.

It's shown in a window of Kalibre's own, 600 by 500 in the middle of the
screen (resizable from 300 by 300), and Kalibre's other windows wait until
it's answered (a press there brings it forward), as JUCE's did.

## How to use it

Nothing in Kalibre calls it directly: `uikf::FilePanels::open` shows it
when it's the one to show. For tests and tools:

```cpp
auto close = uikf::showDrawnFilePanel (panel, [] (const kf::ui::FilePanel::Chosen& c) { … });   // none chosen: cancelled
uikf::drawnFilePanel();   // the one open (its FileChooserBox), or nullptr
close();                  // closed, unanswered
```

The parts on their own:

```cpp
kf::ui::FileBrowser::Filter filter ("*.wav;*.aif", {});            // files; folders ("*": any)
kf::ui::FileBrowser browser (kf::ui::FileBrowser::openMode | kf::ui::FileBrowser::canSelectFiles, start, &filter);
kf::ui::FileChooserBox box ("Import Audio", {}, browser, false);   // false: don't ask before writing over
box.finished = [] (bool chosen) { … };   // browser.getSelectedFile (i) for each of getNumSelectedFiles()
box.ask = [] (const kf::ui::FileChooserBox::Asked&, auto answer) { … };   // the app's questions
```

A test can give the path box its own roots, so it shows the same on any
computer (JUCE's `getRoots` is virtual for the same):

```cpp
kf::ui::FileBrowser::rootsForTests() = [] (std::vector<kf::String>& names, std::vector<kf::String>& paths) { … };
kf::ui::FileBrowser::rootsForTests() = nullptr;   // the system's again
```

## Threads

The message thread only. The folder is read when it's shown, not on a
thread of its own as JUCE's was.

## Each system

Only Linux shows it, and only with neither kdialog nor zenity installed.
The Mac and Windows always show their own. The tests show it on every
system. Its places at the top are JUCE's for each system (the drives with
their labels on Windows; home, documents, music, pictures, desktop and the
disks in `/Volumes` on the Mac).

## Switches and settings

None. `KALIBRE_JUCE_FILE_PANELS=on`, which brought JUCE's `FileChooser`
back, is gone (layer 7).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Kalibre's own drawn panel on Linux, where the desktop's was expected | Neither kdialog nor zenity is on the PATH | Install zenity (GNOME) or kdialog (KDE) |
| A folder's new files aren't listed | The list is read when the folder's shown, and again when Kalibre comes back to the front | Go up and back in, or click another app and Kalibre again |
| Hidden files aren't listed | JUCE's rule: hidden until asked | Ctrl+H |

Look for `FileBrowser::readFolder`, `FileChooserBox::okPressed` and
`showDrawnFilePanel` in a crash report from inside it.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/file-panels/`, `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The rows (sorted, hidden and unsuitable left out, sizes and dates), the path box's places, a click, Return into a folder, up, a path typed in either box, Ctrl+H, saving, choosing folders, several; each part's place | "Kalibre's drawn Open and Save panel … is JUCE's FileBrowserComponent…" (6 panels, 27 steps, JUCE's on the same folder beside it; failed first with the name box's label 4 points too wide, and with a plain sort in place of JUCE's) | passes | passes |
| The box: its buttons' words, places and state, New Folder when saving, a double-click choosing, asked before writing over | "the box around Kalibre's drawn Open and Save panel is JUCE's FileChooserDialogBox…" (failed first: the title's height, the Open button 16 too narrow) | passes | passes |
| The path box typed into | "a combo box typed into (the drawn panel's path box) is JUCE's setEditableText…" (failed with the change not told) | passes | passes |
| Shown in a window that holds the others back, answered, cancelled, closed unanswered | "an Open or Save panel is never JUCE's…" | passes | passes |
| Drawn with Kalibre's look | by eye (`KALIBRE_TEST_PICTURES`) | dark grey size and date on a dark panel | readable (Kalibre's secondary words): **better** |
| Files' own icons | by eye | none on Linux (JUCE asked the desktop for none) | a folder's or a page's shape |
| The window | by eye | no title bar (the title drawn inside) | Kalibre's window frame with the title too, so it can be moved |
| The path box's roots on this computer | "Kalibre's drawn Open and Save panel … is JUCE's FileBrowserComponent…", while JUCE was here | its getRoots | the same, each name and path |

JUCE's answers are kept (0199 layer 7, piece 8, step c):
`Tests/App/References/file-panels/`, a file per system, with the scratch
folder, the home folder and the working folder written as `<dir>`, `<home>`
and `<cwd>`, the files dated one moment read in UTC, and the path box given
the same made-up roots on both sides (`rootsForTests`, JUCE's `getRoots`
overridden), so they're the same on any computer; while JUCE was here it
was asked again. Broken on purpose (zenity's `--confirm-overwrite` written
otherwise: 12 lines; the date without its apostrophe: 31), each fails.

## Measures

None: it's shown rarely, and reads one folder at a time.

## History

- 18 December 2026: made (0199 layer 7, piece 6, step 3), JUCE's
  `FileBrowserComponent`, `FileListComponent`, `DirectoryContentsList` and
  `FileChooserDialogBox` ported; `KALIBRE_JUCE_FILE_PANELS` gone; the combo
  box typed into (`kf::ui::ComboBox::setEditableText`) and JUCE's size words
  (`kf::File::descriptionOfSizeInBytes`) added for it.
- 20 December 2026: the tests on JUCE's answers kept (0199 layer 7, piece 8,
  step c); `FileBrowser::rootsForTests`, so the path box shows the same on
  any computer.
- 21 December 2026 (0201, step 9): the drawn panel written again: its
  private parts by Kalibre's own names, a folder remembered in the path box
  in one place, the system's places added by two small helpers, the rows
  chosen gathered at once; its notes in its own words. Its tests pass
  unchanged.
- 23 December 2026 (0214): the Mac's own Open panel isn't given the kinds of file; the caller's own rule is asked of each.
