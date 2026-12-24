# When something goes wrong

From what the musician sees to the part to suspect. Each row points at the
part's own page, which goes into detail. Add a row whenever a new kind of
trouble is found, with the build it was found in.

Before anything else, get:

1. **The build number** (Kalibre > About Kalibre, or the crash report's
   first lines).
2. **The crash report**, if Kalibre quit:
   `~/Library/Application Support/Kalibre/Crash Reports` on the Mac,
   `%APPDATA%\Kalibre\Crash Reports` on Windows, `~/.config/Kalibre/Crash
   Reports` on Linux (or wherever `KALIBRE_FOLDERS` moved them, see
   [folders.md](folders.md)). Its stack names the functions: a name with
   `kf::` is the framework's; a plug-in's own library name (SINE Player,
   Kontakt) is the plug-in's.
3. **What was happening**: playing or stopped, which window was open, the
   last thing clicked.

| What the musician sees | Suspect first | Then |
| --- | --- | --- |
| Kalibre quit, the report's stack is inside a plug-in's library | The plug-in, and how Kalibre gave it its state or window | The patch or state Kalibre wrote (Build 489's SINE crash, 0190). Stage 1 will keep these from taking Kalibre down. |
| Kalibre quit, the stack is in `kf::` | That part | Its page's "When it goes wrong" |
| A plug-in apart went silent; the message line says it stopped | Its helper crashed or was ended | [plugins-apart.md](plugins-apart.md), [apart-channel.md](apart-channel.md): its crash report, Load Again |
| A plug-in won't load apart: "its helper ended with N" | The helper, as it opened the plug-in | [plugins-apart.md](plugins-apart.md), "When it goes wrong" |
| A plug-in's window apart in the wrong place, lagging, or covered by Kalibre's | Where Kalibre wrote it against where the helper showed it | [plugins-apart.md](plugins-apart.md), "When it goes wrong" |
| Apart and in Kalibre sound different (a null test fails) | The stand-in or the helper, unless the test's control fails too (then the song: Kalibre Synth's Noise) | [plugins-apart.md](plugins-apart.md); `Tests/App/TestApartPlugins.cpp` |
| A plug-in apart drops out now and then | Its answers miss the block's deadline | [apart-channel.md](apart-channel.md): is the helper's thread real-time? |
| Helpers left running after Kalibre quit | A helper not waiting on its doorbell | [apart-channel.md](apart-channel.md) |
| Settings, plug-in list or autosaves missing or not where expected | Folders | [folders.md](folders.md): is `KALIBRE_FOLDERS` set? |
| Clicks, dropouts, the load meter high | The engine (stage 2) | The [benchmark](benchmark.md)'s `audio.*` and `automated.*` for that build against the last; Kalibre's own load per track (0038) |
| A click when adding a track or plug-in while playing | The engine's rebuild | `change.worstBlock` in the [benchmark](benchmark.md) |
| The window slow to answer, scrolling stutters | The window's drawing | `window.*` and `response.edit` in the [benchmark](benchmark.md) |
| A song slow to open | Reading the file, then the engine made ready | `song.read` and `song.open` in the [benchmark](benchmark.md) |
| A run's numbers worse than the last | The change between the two builds | [benchmark.md](benchmark.md), "Reading the numbers": run both on one machine before believing it |

## Crashes now and then, or sound that breaks only sometimes (0220)

Two threads at the same thing, or memory used after it's let go. The
compiler can watch for both:

```sh
tools/thread_checks.sh ../kalibre-threads "engine: " "apart"   # the engine's tests, two threads at once
cmake -B ../kalibre-memory -G Ninja -DKALIBRE_BUILD_APP=OFF -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -g"   # the core's, its memory
```

GitHub's "Memory and threads (Linux)" does both for the core on every build.
Read a report from its first line down: "Write of… by" and "Previous … by"
are the two sides, each with where it was. One that's harmless goes into
`tools/thread_checks.txt` with why.
