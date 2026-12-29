# UAT, 29 December 2026: saving, autosaving and loading

Asked for by the musician after 0246, on Kalibre 1.1.1 before its release: the real app on the musician's Mac, driven by its menus and its agents' tools (0099), with
settings and songs of its own (`KALIBRE_FOLDERS`), so nothing of the musician's was touched. Everything found was fixed the same day, each from a test that
failed first but number 5 (0247, and `Tests/App/TestKeepingSafe.cpp`).

The song made for it: two tempos, a change of time, a key, eight tracks (a synth and a reverb with every control set by chance, two sounds, a return, a folder), a track
with two versions, notes, a name in accents and Japanese, and two versions of the song. Then a copy of the musician's own `Template.kalibre` (22 MB, 282 tracks, 262 plug-ins).

## What was found

1. **A song's folder, moved, lost its audio**, recordings too, even after Collect All Files. Fixed.
2. **Collect All Files played the wrong sound**: of two different files of one name, as long as each other, it kept one. Fixed.
3. **A song's other version lost its audio** when the song was collected, archived, relinked, saved elsewhere or moved: only the version playing was looked at. Fixed.
4. **A song whose file was deleted while it was open became "Untitled"**, and its collected audio was missing. Fixed: it's that song still, and Save puts it back.
5. **After a crash, nothing was offered if a song was opened from the Finder.** Fixed.
6. **Opening a song that isn't there** said its file was empty. Fixed.
7. **A template of Tracks and Plug-ins had the other version's music in it**, and one with the music lost its audio if the song had been collected. Fixed.
8. **A template of the same name was replaced without a word.** Fixed: it asks.

## What was tried

| | How | |
| --- | --- | --- |
| Save, quit, open again | Every track, clip, note, control, tempo and version compared | The same |
| Save again, and Save As cancelled | The song's file, its title, the next Save | Right: it stays that song, and Save doesn't ask |
| The activity log | Beside the song | Kept |
| Autosave | A change, then waiting: two songs called Twin in two folders | At 3 minutes, one each; the songs' own files untouched |
| Crash with a song never saved | The app ended at once after an autosave, then started | Offered; restored whole |
| Crash with a saved song | The same, then Save | Offered; the same to the last value; saved to the right Twin |
| Crash after saving | | Nothing offered, rightly |
| Crash, then a song opened from the Finder | | Nothing offered (5), then offered over the song |
| Quit with changes | Cancel, then Don't Save | Stays open; quits with the file as it was, and nothing offered next time |
| Backup | Small changes for 15 minutes | At 15 minutes, whole, in Backups beside the song |
| Open a Backup, then Save | The file compared with the backup | The same but for its name and the time worked |
| A moved song folder, the old one gone | Exported in both versions | Lost (1, 3), then both whole |
| Damaged, not a song, from a newer Kalibre | Opened | Each says which |
| A song that isn't there | Opened | Wrong words (6), then right |
| Templates | With and without the music | Wrong (7, 8), then right |
| The musician's Template, a copy | Opened and saved | All 262 plug-ins' settings the same; opens in 10 s |

## Not tried by hand

- **The Save panel into another folder, and the question before a template is replaced.** The Mac's panel couldn't be driven all the way and the screen locked near the end; tests do both.
- **A drive pulled out, or full.** Tests make a full disk; a real drive is for the musician.
- **Windows and Linux.** The same tests run there on GitHub.
