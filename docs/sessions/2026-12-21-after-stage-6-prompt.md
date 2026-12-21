# Prompt: after stage 6 (21 December 2026)

The prompt the musician starts the next session with, written at the end of
the session that finished layer 7 (Build 919 green) and began the
after-stage-6 order. Paste everything below the line.

---

Carry on with Kalibre after stage 6 ("JUCE gone", decision 0199, done with Build 919). First read Build 920, then the choices I've made on the questions below, then the audit's open items.

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/framework-stage-1-layer-7, pull request KallumS/Kalibre#65 (never push to main). Always cd there first: it's not the folder the session starts in.
- Read first: CLAUDE.md; docs/sessions/2026-12-14-juce-gone.md ("Left, in order", its 21 December entry first, and "To try on the Mac"); docs/research/STAGE-6-PLAN-AUDIT-2.md (the plan checked against what was done); docs/decisions/0200-own-mp3-encoder.md; 0199's Progress from "Build 916". The chat is backed up in docs/sessions/ (the last 2026-12-19-step-8-chat-history-part-6.md).
- CI: Build 919 (fc11e1c9) passed on all three systems. Build 920 (run 50700280821, a11ce63e: shine's download removed, the Spectral warp's timing fix) was still running when the session ended: read every job. After it, 3bd2e9a2 (Ogg and Opus tags read as UTF-8) and the records were pushed with [skip ci]: the next CI run tests them.
- Done after stage 6: shine replaced by Kalibre's own MP3 encoder, writing shine's bytes exactly, shine no longer downloaded (0200); Windows' sharp drawing on high-resolution screens; the JUCE half's dead hooks out of the app; the notices' gaps; 22 pages no longer naming JUCE as present; Signalsmith Stretch kept (1.4.0 is its newest) and Kalibre's use of it mended (Spectral sounds had come about 60 ms late, 0022); Ogg and Opus tags read as UTF-8 ("café", not "cafÃ©"); what Kalibre Player needs, docs/research/KALIBRE-PLAYER-NEEDS.md (the player unchanged).
- Questions I was asked at the end (my answers come with this prompt, or ask me again):
  1. The libraries JUCE left in ThirdParty/: all the newest release but zlib (1.3.2; 1.4 since November) and LV2's (lilv 0.24.12 against 0.28.0, serd, sord, sratom years behind). Update them (downloads: say what, from where, how big, before getting them) or leave them?
  2. nlohmann/json: replacing it is a stage of its own (30 files, the song file written through it, 56 save and load hooks on its macros), for a few seconds of build time. Keep it (recommended) or replace it?
  3. The family engines with no licence file.
  4. tools/__pycache__/juce_uses.cpython-314.pyc is tracked in git (since fc6cf60f): stop tracking it?
- Still open from the audit (its items 3, 4, 5, 8): plug-ins apart off by default; by-hand parity rows not yet checked though the pages say all were; five measures never taken (dropouts at 64 samples, build time, song loading, a benchmark that fails the build, frames a second); promised work with no plan yet (Wayland, AT-SPI, Metal/DXGI, TSF, ASIO, Windows MIDI Services, PipeWire, the graph rewiring only what changed, shared helpers, per-plug-in Run Apart). Also left: the plug-in-apart window's Host::Other and the hosts' choose(), JUCE-era hooks that run through the helper's wire.
- Two things from the UAT were seen once and not fixed: the first launch played no sound, and XO's first load took over 10 minutes. Don't chase them unless I report them again.
- ../Kalibre-890-menus is a git worktree with an older fixed app. Leave it alone; remove it with git worktree remove only once I say I'm on layer 6's CI build or later.
- A new major version follows stage 6: old preferences and songs needn't keep working (0199's Consequences).
- I'm near my weekly limit at times: commit and push after each step, keep the session record and the chat backup current, and if I say I'm about to run out, back up and write the next prompt at once.

What to do, in order:
1. Build 920: read every job on all three systems (gh run view <run> --json jobs; logs with gh api --allow-escape-sequences repos/KallumS/Kalibre/actions/jobs/<id>/logs | perl -pe 's/\e\[[0-9;]*[A-Za-z]//g'), fix what fails, each from a test that fails first; rerun a job that says "not acquired by Runner". Then one CI run for what came after it (the Ogg tags), until all three are green; tell me the build number and where the Mac app is (Actions > Build > Kalibre-macOS).
2. My answers to the four questions, each done as I say.
3. The audit's open items, one at a time, in the order I choose (ask me if I haven't said).
4. Each step: build, the core's tests (cmake --build build-core && ./build-core/KalibreTests, all must pass) and the app tests it touches, docs (the part's page in docs/framework/, CHANGES.md under the day's heading, the decision's Progress, the session record, CLAUDE.md's "Where it was left", FEATURES.md and the user guide when what I see changes), then a commit with [skip ci], pushed; CI once a piece of work is finished.
5. Before you stop: tell me in plain words what I'll notice, bring "To try on the Mac" up to date, back the chat up (python3 -I tools/export-chat.py <transcript> <out> "Title" "Description" "<since, UTC>", from where part 6 stopped), and write me the next session's prompt the same way as this one (docs/sessions/).

How to run things:
- Build: cmake --build build (Debug Ninja; the app is build/Kalibre_artefacts/Debug/Kalibre.app). cmake --build build -- -k 0 shows every error at once. Never build while tests run; never two test runs at once. Leave build-release alone (my Mac's own Release build).
- App tests: ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "<filter>" with KALIBRE_FOLDERS set to a scratch folder, printing only "N tests passed", FAIL lines or the failure count. To run many, each alone: build/scripts/list.py and run.py (on this Mac, not in git; copy them to your scratch folder). python3 -I list.py <out> (from the repo) lists every allowed test name (about 755, the forbidden ones left out); python3 -I run.py <scratch> <list> <results> runs each alone in a fresh folder, 400 s at most, one line each. A full run takes about 31 minutes: run it in the background.
- The test lists and runner: write a list of the allowed tests' names (every TEST name in Tests/App except the forbidden ones below and those that fail on this Mac) and run each alone with a 400-second limit, as the last sessions did.
- A test run alone, outside its group, can fail where it passes in CI's order. Run it in its group before deciding.
- Known failures on this Mac only: "browser: the patches found are kept…" (the Anvil one: the Kalibre Test Drive plugged in has the Anvil patch the test thinks no drive has); "plug-ins: a second scan skips what's known…" and "plug-ins: one uninstalled since it was scanned…" (they scan every real plug-in here: CI's to run); "questions: plug-ins in the rack step aside too…" and "questions: plug-in windows in the main window step aside…" (look at CI); "own hosting, VST3: apart, its own window is shown by its helper…" now and then; "stage 6 (0199, layer 2): a combo box's list…" only with KALIBRE_DRAWN_MENUS=on; "ui (0197, layer 7): the settings windows are Kalibre's own…" while AudioSwift is installed. With the Mac busy, now and then: "a timer's first call comes after its interval", "the Video tab's film…" and "ui (0197, layer 4): Kalibre's own combo box is clicked…". Tests built only for Linux or Windows (ALSA, JACK, WASAPI, VB-CABLE, their windows, and "network midi: another computer joins…") say "0 tests passed" here: expected.
- Tests that press keys or click in windows fail while I'm using the Mac: run them again when I say it's idle before chasing them.
- Only one Kalibre can run at a time. To try the real app, ask me to quit mine first, and use scratch folders (KALIBRE_FOLDERS) unless the test needs my real song or plug-ins. My settings may be overwritten, but back up ~/Music/Kalibre/Template.kalibre first if anything could touch it.
- A crash: read the report in ~/Library/Logs/DiagnosticReports, or run the test under lldb (lldb --batch -o run -k "thread backtrace -c 14" -k quit -- <binary> "<filter>"). If the address isn't in any loaded file, take vmmap of the running Kalibre before reproducing it and look the address up there.
- GitHub: pushes and API calls need the sandbox off (cd into the repo first). Read CI logs with gh api repos/KallumS/Kalibre/actions/jobs/<id>/logs. Mid-way commits end their first line with [skip ci].

My rules (they still apply):
* Never run KalibreAppTests unfiltered; set KALIBRE_FOLDERS to a scratch folder on every run; the binary takes one case-sensitive filter.
* Never run anything matching (ignoring case) "scan opens", "every list to choose", "turned off by hand", "random settings", "input", "audio device" or "interface".
* Never run the whole "plug-ins" group or "plug-in manager".
* Don't use these filters as written: "keys" (use "keys: "), "rack" (use "rack: "), "meters", "sounds", "library", "sync", "split", "layer 6" (use "stage 6 (0199, layer 6)"), "settings", "multi-core: ", "recording".
* Don't change a test to make Kalibre pass it. A test may only change for an API move, to wait for slow CI, or to correct a test that's brand new.
* Every fix starts with a test that fails first.
* Wrap brace lists inside CHECK in parentheses.
* The Mac's sed is BSD sed: use perl -pi -e, not sed's \b. zsh doesn't split words and globs --include=*.cpp: quote it, or use python. Quote paths (they have spaces).
* Kalibre's own files go through kf::folders.
* Don't crash or stop the Kalibre I have open. Stop only programs you started.
* Ask before cancelling CI runs. Ask before downloading anything (a new library or SDK included: say what, from where, and how big).
* Never commit tools/__pycache__/.
* Commits end with "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>".
* Explain things to me in plain words. I'm a musician, not a developer.
