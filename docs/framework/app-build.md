# How the app is made (`cmake/App.cmake`)

**In one sentence:** how Kalibre's build turns the code into Kalibre.app on
the Mac, Kalibre.exe on Windows and Kalibre on Linux, with its icon, its
name and version, and the file kind it opens.

**Status:** Kalibre's own (0199, layer 7, piece 2); JUCE's modules still
built in until JUCE's fetch goes (piece 9).
**Code:** `cmake/App.cmake` (`kalibre_program`, the `Kalibre` target), `Resources/Info.plist.in`, `Resources/Kalibre.rc.in`, `Resources/AppIcon.icns`, `Resources/Icon.ico` · **Tests:** the Info.plist compared key for key with JUCE's, by hand (below) · **Decision:** 0199

## What it does

Until layer 7, JUCE's `juce_add_gui_app` made the app and
`juce_add_console_app` the tests and tools. Kalibre's CMake does it itself
now, the same things in the same places:

- **The Mac:** `build/Kalibre_artefacts/<Debug or Release>/Kalibre.app`, a
  bundle (`MACOSX_BUNDLE`) with `Contents/Info.plist` (from
  `Resources/Info.plist.in`: the name, `com.kallumshah.kalibre`, the
  version, macOS 12 at least, the microphone question's words, and
  `.kalibre` songs as its documents), `Contents/PkgInfo` (`APPL????`), the
  icon `Contents/Resources/AppIcon.icns` (the one JUCE made from
  `Resources/Icon.png`, kept) and JUCE's `RecentFilesMenuTemplate.nib` for
  JUCE's menu bar's Open Recent, until the menu bar is Kalibre's own (piece
  7). The linker signs it for this Mac as it did; CI signs the release
  (`codesign --sign -`), as before. No entitlements (JUCE's file was empty).
- **Windows:** `Kalibre_artefacts/Release/Kalibre.exe`, a windowed program
  (`WIN32`, starting at `WinMain`, `Source/App/MainWin.cpp`) with its icon
  and version written into it (`Resources/Kalibre.rc.in`, as JUCE wrote its
  `resources.rc`; the icon `Resources/Icon.ico`, 16, 32, 48 and 256 pixels
  from `Icon.png`).
- **Linux:** `Kalibre_artefacts/Release/Kalibre`, a program; CI puts it in
  the `.tar.gz` with `Resources/linux` (its `.desktop` file, icon and
  installer).
- **The tests and tools** (`KalibreAppTests`, `KalibreRender`,
  `KalibreBench`): plain programs in `<name>_artefacts/<config>/`.
- **Licences.txt** (piece 3): every library's licence in one file, made
  when the build is configured by `cmake/Licences.cmake` from each
  library's own licence file where it lies (`ThirdParty/`, `Engines/`,
  what CMake downloads), with `Resources/licences/README.txt` as its
  opening. A licence file that isn't there stops the configure, so a
  library moved or updated can't lose its notice unseen. `kalibre_program`
  ships it with every program: in `Kalibre.app/Contents/Resources` on the
  Mac, beside the program elsewhere (CI's Windows and Linux packages copy
  it in). About Kalibre's **Licences…** opens it (`MainView::licencesFile`).
  A new library: add its `kalibre_licence(...)` line there, and its row in
  `ThirdParty/README.md` if it's kept in the repository.

`kalibre_program` puts a program where JUCE put it and gives it the two
settings JUCE's makers gave (`JUCE_STANDALONE_APPLICATION`,
`JUCE_IN_APP_PURCHASES=0`) while JUCE's modules are still compiled in.

## How to use it

`cmake --build build` makes them all; `--target Kalibre` the app alone.
The version is `KALIBRE_BUILD` (CI's run number, 0151) as `<build>.0.0`.

## Threads

None.

## Each system

Above. The icon is one picture for all three (`Resources/Icon.png`; Linux's
own 512-pixel copy in `Resources/linux`).

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Double-clicking a `.kalibre` song doesn't open Kalibre | The Info.plist's document types | `plutil -p Kalibre.app/Contents/Info.plist`; compare with `Resources/Info.plist.in` |
| No icon, or the wrong one | The icon isn't in the bundle or the `.exe` | Look in `Contents/Resources`; on Windows the file's Properties |
| The Mac asks nothing before recording | `NSMicrophoneUsageDescription` missing | The same `plutil -p` |
| The configure stops: "…'s licence isn't at …" | A library moved, or its download changed | Find its licence file and fix the path in `cmake/Licences.cmake` |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's app maker (`juce_add_gui_app`) and its Open Recent menu template went with it; the rows were proved against JUCE's before.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The Mac's Info.plist, key for key | `plutil -convert json` of both, compared (16 December, below) | passes | passes: the same keys and values |
| The bundle's files (the program, PkgInfo, icon, menu template) | listed both ways | passes | passes |
| Windows' icon and version | CI's Windows build | passes | to see on CI |
| The app starts and opens a song | the app tests; by hand | passes | passes (Mac) |
| Every library's licence shipped and shown | "stage 6 (0199, layer 7): About Kalibre says Kalibre's licence…" | JUCE shipped none | passes (it failed first, with no file) |

## Measures

None.

## History

- 16 December 2026: made by Kalibre's own CMake in place of
  `juce_add_gui_app` and `juce_add_console_app` (0199, layer 7, piece 2).
  The same day, Licences.txt with every program and About Kalibre's
  Licences… (piece 3).
