# Prompt: the UAT after the GPL v3 (21 December 2026)

The prompt the musician starts the next session with, written at the end of
the session that updated the libraries JUCE left, wrote again every part of
Kalibre first written after JUCE's code, and put Kalibre and all the
family's devices under the GNU GPL v3 (0201). Paste everything below the
line.

---

Run a full UAT (user acceptance test) of Kalibre as it is now: the first build with no JUCE in it, every part written after JUCE's code written again, the libraries JUCE left on their makers' own files, and Kalibre under the GNU GPL v3. Find what's wrong before I use it for real. Report first; fix only what I choose, each from a test that fails first.

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/framework-stage-1-layer-7, pull request KallumS/Kalibre#65 into main (never push to main). Always cd there first: it's not the folder the session starts in.
- Read first: CLAUDE.md; docs/sessions/2026-12-14-juce-gone.md ("Left, in order", its first entry, and "To try on the Mac", items 1 to 27); docs/decisions/0201-gpl-v3-rewrite.md (what was written again, step by step); docs/uat/2026-12-16/README.md (the last UAT: its shape, and what it found); docs/decisions/0109-what-the-uat-song-found.md (how a UAT's findings are fixed). The chat is backed up in docs/sessions/2026-12-21-gpl-v3-chat-history.md.
- CI: Build 929 (step 10) failed on Windows' Opus (an Intel machine; its answers are kept now) and once on the Mac's sound-card timing test ("devices (0193, layer 6): Kalibre's own CoreAudio plays the Mac's chosen output…": 251 blocks where about 188 were expected, on CI's virtual sound card). Builds 930 (step 11) and 931 (the GPL v3, all the code as it is now) came after it; the session's last pushes were docs and the engines' records only, with [skip ci]. Read every job of Builds 930 and 931 on all three systems first (gh run view <run> --json jobs; logs with gh api --allow-escape-sequences repos/KallumS/Kalibre/actions/jobs/<id>/logs | perl -pe 's/\e\[[0-9;]*[A-Za-z]//g'). If anything fails, tell me what and fix it first, each from a test that fails first, then CI again until all three are green. If the sound-card timing test fails again, it's real: look into it.
- The UAT's build: the newest green run's Kalibre-macOS (Actions > Build > Kalibre-macOS). Getting it is a download: ask me first, saying which run and how big. Run it from a copy, not over my installed Kalibre, and check About says its build number.
- Only the Mac, unless I say otherwise (Windows and Linux aren't UATed).

What to do, in order:
1. CI, as above, until the newest run is green on all three; tell me its build number.
2. Before touching the real app: ask me to quit my Kalibre (only one can run). Back up ~/Music/Kalibre/Template.kalibre and leave it unchanged (check it byte for byte at the end). My settings may be overwritten. Note what isn't on the Mac (an audio interface, a MIDI keyboard) and mark those rows "couldn't try".
3. Make a UAT song in the real app, in a folder of its own under ~/Music/Kalibre, as the last UAT did, through File > Studio > AI Agents… (MCP, docs/AGENTS.md) and by hand. 8 bars or so, looped, with a variety of devices and ways of putting notes in:
   - Kalibre's own devices: Kalibre Synth, Sampler and Drums; Instant Virtual Instrument (Load Demo Sound, its keyboard, the zone map, Text Size, Export SFZ…).
   - The family's devices: Audio Drawer, Waveshape Drawer, Audio Gen, Filter Drawer, EQ Drawer, Transient Shuffler, Reverberator, Reese Basser, Trombolese, AutoCC, Instrument Creator, Legato Creator, ScaleView; and the tools (Good Idea, Starting Blocks, Midi Catalogue, Orchestration Helper, DAW Battle Pass).
   - Real plug-ins of every kind: VST3, AU, CLAP and LV2 (if any LV2 is installed), Kontakt, SINE, Serum, FabFilter, Valhalla and the rest; Melodyne by ARA on a clip; one plug-in running apart; a group, a bypass, a sidechain, MIDI between tracks.
   - Notes drawn in the piano roll (velocity drags too), steps in Drums, a MIDI file dropped in, a Lua script's notes, an automation lane.
   - A film in the Video tab, its sound on a track.
4. Then the checks:
   - "To try on the Mac" 1 to 27, each a row.
   - Sound files: import a WAV, AIFF, FLAC, Ogg Vorbis, Opus and MP3, then export the song as each kind and import the exports back. Compare with the sources (null them, measure the difference): the libraries are their makers' own files now, and nothing should sound different. Collect and Archive (zips), and an LV2 plug-in's saved settings, on the newer zlib and LV2 libraries.
   - Save, close, open again: everything as left. Open my older songs (Template.kalibre: open, look, close without saving).
   - About Kalibre: it says the GNU General Public License, version 3, and where the source is; Licences… opens Licences.txt, every library listed, with no AGPL in it.
   - The menus, questions, Open and Save panels, combo boxes, a device's window and its list of controls, the tree views, the windows' sizes and resize corners, themes, VoiceOver, ⌘W and Esc in each window: every part written again for the GPL v3 should look and behave exactly as before.
   - Quit with plug-ins' panels in the rack, from the menu, ⌘Q and the Dock (the last UAT's crash was there).
5. Write it up as docs/uat/<today>/README.md with the pictures beside it, as docs/uat/2026-12-16/ did: what was found, most important first (what's wrong, how to make it happen, what was seen); then the list, each row works / wrong / couldn't try / not tried, with notes; then the pictures. Commit with [skip ci] and push.
6. Tell me in plain words what's wrong, most important first, and ask which to fix and in what order. Then fix what I choose, each from a test that fails first, the write-up updated with what was fixed; CI once the fixes are done.
7. Each step: build, the core's tests (cmake --build build-core && ./build-core/KalibreTests, all must pass) and the app tests it touches, docs (CHANGES.md under the day's heading, the session record, CLAUDE.md's "Where it was left", FEATURES.md and the user guide when what I see changes), then a commit with [skip ci], pushed; CI once a piece of work is finished.
8. Before you stop: bring "To try on the Mac" up to date, back the chat up (python3 -I tools/export-chat.py <transcript> <out> "Title" "Description" "<since, UTC>"), and write me the next session's prompt the same way as this one (docs/sessions/).

Known, so not news:
- Two things from the 16 December UAT were seen once and not fixed: the first launch played no sound, and XO's first load took over 10 minutes. Note them if they happen again; don't chase them unless I say so.
- Optional, only if I ask: the copy of Licences.txt beside the test program isn't refreshed when only Licences.txt changes (a developer build's quirk; the app's own copy is fine), and Lv2Instance.cpp was renamed in 0201's step 10 but not rearranged.
- Instrument Creator's, Reese Basser's and Reverberator's `plugin` branches wrap the effect in JUCE: their source is GPL v3, but a plug-in built with JUCE carries JUCE's AGPLv3 too. It matters only if I hand those plug-ins out.
- ../Kalibre-890-menus is a git worktree with an older fixed app. Leave it alone.
- A new major version follows stage 6: old preferences and songs needn't keep working (0199's Consequences), but say if they don't.
- I'm near my weekly limit at times: commit and push after each step, keep the write-up, the session record and the chat backup current, and if I say I'm about to run out, back up and write the next prompt at once.

How to run things:
- Build: cmake --build build (Debug Ninja; the app is build/Kalibre_artefacts/Debug/Kalibre.app). cmake --build build -- -k 0 shows every error at once. Never build while tests run; never two test runs at once. Leave build-release alone (my Mac's own Release build).
- App tests: ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "<filter>" with KALIBRE_FOLDERS set to a scratch folder, printing only "N tests passed", FAIL lines or the failure count. To run many, each alone: build/scripts/list.py and run.py (on this Mac, not in git; copy them to your scratch folder). python3 -I list.py <out> (from the repo) lists every allowed test name; python3 -I run.py <scratch> <list> <results> runs each alone in a fresh folder, 400 s at most, one line each. A full run takes about 31 minutes: run it in the background.
- A test run alone, outside its group, can fail where it passes in CI's order. Run it in its group before deciding.
- Known failures on this Mac only: "browser: the patches found are kept…" (the Anvil one); "plug-ins: a second scan skips what's known…" and "plug-ins: one uninstalled since it was scanned…" (they scan every real plug-in here: CI's to run); "questions: plug-ins in the rack step aside too…" and "questions: plug-in windows in the main window step aside…" (look at CI); "own hosting, VST3: apart, its own window is shown by its helper…" now and then; "stage 6 (0199, layer 2): a combo box's list…" only with KALIBRE_DRAWN_MENUS=on; "ui (0197, layer 7): the settings windows are Kalibre's own…" while AudioSwift is installed (its MIDI ports missing). With the Mac busy, now and then: "a timer's first call comes after its interval", "the Video tab's film…" and "ui (0197, layer 4): Kalibre's own combo box is clicked…". Tests built only for Linux or Windows say "0 tests passed" here: expected. Tests that play through the Mac's real sound card ("devices (0193, layer 6): …") are CI's to run.
- Tests that press keys or click in windows fail while I'm using the Mac: run them again when I say it's idle before chasing them.
- A crash: read the report in ~/Library/Logs/DiagnosticReports, or run it under lldb (lldb --batch -o run -k "thread backtrace -c 14" -k quit -- <binary> "<filter>"). If the address isn't in any loaded file, take vmmap of the running Kalibre before reproducing it and look the address up there.
- The family's devices: their repositories are KallumS's on GitHub (Engines/engines.json); python3 tools/update_engines.py says which have new commits. Change a device's own repository only when I say so.
- GitHub: pushes and API calls need the sandbox off (cd into the repo first). Mid-way commits end their first line with [skip ci].

My rules (they still apply):
* Never run KalibreAppTests unfiltered; set KALIBRE_FOLDERS to a scratch folder on every run; the binary takes one case-sensitive filter.
* Never run anything matching (ignoring case) "scan opens", "every list to choose", "turned off by hand", "random settings", "input", "audio device" or "interface".
* Never run the whole "plug-ins" group or "plug-in manager".
* Don't use these filters as written: "keys" (use "keys: "), "rack" (use "rack: "), "meters", "sounds", "library", "sync", "split", "layer 6" (use "stage 6 (0199, layer 6)"), "settings", "multi-core: ", "recording".
* Don't change a test to make Kalibre pass it. A test may only change for an API move, to wait for slow CI, or to correct a test that's brand new. Where numbers can't match to the bit, ask me each time.
* Every fix starts with a test that fails first.
* Wrap brace lists inside CHECK in parentheses.
* The Mac's sed is BSD sed: use perl -pi -e, not sed's \b. zsh doesn't split words and globs --include=*.cpp: quote it, or use python. Quote paths (they have spaces).
* Kalibre's own files go through kf::folders.
* Don't crash or stop the Kalibre I have open. Stop only programs you started.
* Ask before cancelling CI runs. Ask before downloading anything (a CI artifact, a library or an SDK: say what, from where, and how big).
* Never commit tools/__pycache__/, and don't untrack it: stage with git add -A -- . ':!tools/__pycache__'.
* Never run tools/other_systems.py while building.
* Commits end with "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>".
* Explain things to me in plain words. I'm a musician, not a developer.
