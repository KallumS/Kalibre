# Prompt: after the UAT (22 December 2026)

The prompt for the next session, if the one that did the UAT of Build 935
has ended. Paste everything below the line.

---

The full UAT of Kalibre Build 935 (the first with no JUCE, under the GPL v3) is done. Fix what I choose from it, then start the speed tests: many tracks at a low buffer.

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/uat-gpl-v3, draft pull request KallumS/Kalibre#66 into main (never push to main). Always cd there first.
- Read first: CLAUDE.md; docs/uat/2026-12-22/README.md (the eight findings, then the rows); docs/sessions/2026-12-14-juce-gone.md ("Left, in order", its first entries); docs/research/OWN-FRAMEWORK.md, "After JUCE" (my order, and the plug-ins for the speed tests).

What to do, in order:
1. Ask me which findings to fix and in what order, unless I've said. Fix each from a test that fails first; say in docs/uat/2026-12-22/README.md what was fixed. Clues so far:
   - Kontakt a black dot (Vst3Host.cpp, attach: with a content scale, the size isn't read again, and starts at 10 by 10). Not proved.
   - Kontakt's crash on quitting: only once its panel has been shown; it's in Kontakt's own exit handlers. Run apart it quits cleanly.
   - MP3s about 1 dB loud: Kalibre's encoder was held to shine's bytes (0200), and its tests keep them. Mending it means those answers change: ask me first.
   - XO tiny in the rack until another tab and back, run apart too.
   - A song "Edited" on opening: Engine's onDevicePluginChanged (Controller.cpp); find which plug-in says it.
   - export_mix (AgentTools.cpp) writes a WAV for .ogg and .opus.
   - An Audio Unit's controls show the default it claims until read (AuHost.mm, Parameter's cached value).
   - The work done at rest belongs to the speed tests.
2. CI once the chosen fixes are done.
3. The speed tests: SINE Player and Kontakt with FabFilter, Baby Audio and Minimal Audio effects, at 64 samples unless I name another buffer. Smooth Operator (Baby Audio) wants its licence: remind me to sign in first. Measure before changing anything; every change proved to leave the sound the same.
4. Each step: build, the core's tests, the app tests it touches, docs (CHANGES.md, the session record, CLAUDE.md, FEATURES.md and the user guide when what I see changes), a commit with [skip ci], pushed.
5. Before you stop: "To try on the Mac" up to date, the chat backed up (python3 -I tools/export-chat.py <transcript> <out> "Title" "Description" "<since, UTC>"), and the next prompt.

Known, so not news:
- No MIDI keyboard or audio interface was plugged in for the UAT; its "couldn't try" and "not tried" rows are still to do.
- Template.kalibre and the song of 16 December are mine: leave them as they are.
- ../Kalibre-890-menus is a git worktree with an older fixed app. Leave it alone.
- I said "Not now" to a Run Apart choice for each plug-in, and no to WebView and to leaving C++.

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
