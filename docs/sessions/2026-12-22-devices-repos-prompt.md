# Prompt: after the devices' repositories and the dead code (22 December 2026)

The prompt for the next session, if the one that pushed the devices (0210) and
pruned the dead code (0211) has ended. Paste everything below the line.

---

Carry on with Kalibre. Done: the UAT's fixes, many tracks at a low buffer (0202 to 0204, 0206), devices in the theme (0205), movement (0207), per-note expression (0208), panels that say what they show (0209), the devices' own repositories (0210, pushed), dead code (0211).

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/uat-gpl-v3, draft pull request KallumS/Kalibre#66 into main (never push to main). Always cd there first.
- Read first: CLAUDE.md; docs/sessions/2026-12-14-juce-gone.md ("Left, in order", its first entries, and "To try on the Mac"); docs/research/DEVICE-REPOS.md.

What to do, in order:
1. The last CI run on the pull request: read it once, and mend what it found. Two failures are expected, both waiting for my word (below).
2. The devices' dead code (0211): if I've said yes and it isn't pushed, push it (no new versions, nothing for ReaPack), then python3 tools/update_engines.py update all, build, and run the "devices (0205)", "devices (0210)", "tool", "JSFX" and "Orchestration" tests. The changes are patches in "/Users/kal/Documents/Kalibre Share/device-changes-not-pushed", one for each repository (git am).
3. Then what I try and find: "To try on the Mac" in the session record. I haven't tried the devices in REAPER itself yet either.
4. Each step: build, the core's tests, the app tests it touches, docs, a commit with [skip ci], pushed; CI once a piece is finished.
5. Before you stop: "To try on the Mac" up to date, the chat backed up, and the next prompt.

Waiting for my word:
- Orchestration Helper's, Starting Blocks' and Starting Blocks Notation's own Mac apps aren't made on GitHub any more: their workflows ask for "macos-14", which is gone. May each ask for a newer one?
- "devices (0205): every change Kalibre makes to its copies of the family's scripts is there…" asks for at least 18 such changes; since 0210 there are none, as the scripts have them of their own: may that minimum go?
- "a picture of Kalibre's own turned to the theme's device colours is JUCE's picture turned…" fails everywhere since 0205 changed those colours on purpose: may its kept answers be today's?
- "clap hosting (0199, layer 4): the test CLAP's window is a view the system embeds…" fails on this Mac: may its sample point move?
- May hiss below about -140 dB count as silence, so TAIP, Saturn 2 and Timeless 3 can rest?
- Note rounding, and Kalibre Synth's filter envelope, differ a little with the buffer size.
- Instant Virtual Instrument's setting cards stop short of the right edge (the original's layout).

How to run things:
- Build: cmake --build build (Debug Ninja; the app is build/Kalibre_artefacts/Debug/Kalibre.app). cmake --build build -- -k 0 shows every error at once. Never build while tests run; never two test runs at once. Leave build-release alone (my Mac's own Release build).
- App tests: ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "<filter>" with KALIBRE_FOLDERS set to a scratch folder, printing only "N tests passed", FAIL lines or the failure count. To run many, each alone: build/scripts/list.py and run.py (on this Mac, not in git; copy them to your scratch folder). python3 -I list.py <out> (from the repo) lists every allowed test name; python3 -I run.py <scratch> <list> <results> runs each alone in a fresh folder, 400 s at most, one line each. A full run takes about 31 minutes: run it in the background.
- A test run alone, outside its group, can fail where it passes in CI's order. Run it in its group before deciding.
- Known failures on this Mac only: "browser: the patches found are kept…" (the Anvil one); "plug-ins: a second scan skips what's known…" and "plug-ins: one uninstalled since it was scanned…" (they scan every real plug-in here: CI's to run); "questions: plug-ins in the rack step aside too…" and "questions: plug-in windows in the main window step aside…" (look at CI); "own hosting, VST3: apart, its own window is shown by its helper…" now and then; "stage 6 (0199, layer 2): a combo box's list…" only with KALIBRE_DRAWN_MENUS=on; "ui (0197, layer 7): the settings windows are Kalibre's own…" while AudioSwift is installed (its MIDI ports missing). With the Mac busy, now and then: "a timer's first call comes after its interval", "the Video tab's film…" and "ui (0197, layer 4): Kalibre's own combo box is clicked…". Tests built only for Linux or Windows say "0 tests passed" here: expected. Tests that play through the Mac's real sound card ("devices (0193, layer 6): …") are CI's to run.
- Tests that press keys or click in windows fail while I'm using the Mac: run them again when I say it's idle before chasing them.
- A crash: read the report in ~/Library/Logs/DiagnosticReports, or run it under lldb (lldb --batch -o run -k "thread backtrace -c 14" -k quit -- <binary> "<filter>"). If the address isn't in any loaded file, take vmmap of the running Kalibre before reproducing it and look the address up there.
- The family's devices: their repositories are KallumS's on GitHub (Engines/engines.json); python3 tools/update_engines.py says which have new commits. Change a device's own repository only when I say so. They have Kalibre's themes and fades of their own (0210): the same block, `kt_…`, in every JSFX, and a `…_look.lua` in every Lua tool.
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
