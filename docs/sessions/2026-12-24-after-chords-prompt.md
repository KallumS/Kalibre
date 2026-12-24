# Prompt: after the chord comparison (24 December 2026)

The prompt for the next session. It takes over from `2026-12-24-after-studio-pro-prompt.md`. Paste everything below the line.

---

Carry on with Kalibre. Done lately: Studio Pro's eight findings mended (0229); the Start Screen (0230); every message short and impersonal (0231); chords and keys found anew, and from audio (0232); a chord typed over a detected one changes the music (0233); all of it compared with Cubase, Studio Pro and Bitwig (docs/uat/2026-12-24-chords); and Kalibre is version 1.0.0 (0234). Each update after it raises the last number unless I say otherwise; the 1.0.0 to 1.9.0 in November's pages are an early numbering, not these.

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/uat-gpl-v3, draft pull request KallumS/Kalibre#66 into main (never push to main). Always cd there first.
- Read first: CLAUDE.md; docs/sessions/2026-12-14-juce-gone.md ("Left, in order", its first entries, and "To try on the Mac"); docs/uat/2026-12-24-chords/README.md, and the Studio Pro, Bitwig, Cubase and audio reports beside it.
- The songs and exports: "/Users/kal/Documents/Kalibre Share/Cubase tests" and "Bitwig tests", "Studio Pro tests" and "Chord tests" beside it (not in git; Chord tests/tools/README.txt says what marks what). The scripts: docs/uat/2026-12-24-cubase/measure and docs/uat/2026-12-24-bitwig/measure, and build/scripts/24-december on this Mac.

What to do, in order (skip what I haven't answered, and ask):
1. Read the build started at the end of 24 December: the first with 0229 to 0233 in it.
2. Four pull requests wait for me to merge: Midi Suggester 9, Midi Variator 9, Miderator 11, Noterator 14. Once Midi Suggester's is, put its ref in Engines/engines.json back to main.
3. My answers to what's under "Waiting for my word".
4. Then what I try and find: "To try on the Mac" in the session record (50 to 91).
5. Each step: build, the core's tests, the app tests it touches, docs, a commit with [skip ci], pushed; CI once a piece is finished.
6. Before you stop: "To try on the Mac" up to date, the chat backed up (build/scripts/24-december/chat.py), and the next prompt.

Waiting for my word:
- The chords where Kalibre, Cubase, Studio Pro and Starting Blocks disagree (the chord report's tables): which names are right. A change to the finder goes to the four repositories as well.
- The MIDI export's empty tracks for audio tracks and returns; Cubase's group tracks brought in as folders, not only said to be left out.
- "App tests, Kalibre's own way" (each plug-in in a program of its own, not the default, allowed to fail on GitHub): two tests fail there on all three systems, "review (0220): what a plug-in changed itself…" and "UAT 23 December: choosing a track makes its plug-in's window once…". A real fault there, or tests that only mean something without it? Look into it?
- Every Track doesn't say when one of its files clips.
- The other repositories' pull requests to merge (listed in the session record's "Left, in order", under "The review's findings fixed"), Reese Basser's first: Kalibre has its 1.5 from the branch.
- "window…" in the core tests (`Tests/Framework/TestWindow.cpp`, line 85): it lets go of its made-up screen before the window that uses it, which the memory check sees. May the two lines swap places? Until then that one kind of check is off.
- May Reverberator and Filter Drawer rest when silent? Afterwards they'd differ by about 0.0000000000000002, far below hearing, so not the same to the bit (0202's last part).
- Orchestration Helper's, Starting Blocks', Starting Blocks Notation's, Miderator's and Noterator's own Mac apps aren't made on GitHub any more: their workflows ask for "macos-14", which is gone. May each ask for a newer one?
- "clap hosting (0199, layer 4): the test CLAP's window is a view the system embeds…" fails on this Mac: may its sample point move?
- May hiss below about -140 dB count as silence, so TAIP, Saturn 2 and Timeless 3 can rest?
- Note rounding, and Kalibre Synth's filter envelope, differ a little with the buffer size.
- Digital silence gets the dither's noise in 16- and 24-bit exports, as in most DAWs: leave it?
- Instant Virtual Instrument's setting cards stop short of the right edge (the original's layout).

How to run things:
- Build: cmake --build build (Debug Ninja; the app is build/Kalibre_artefacts/Debug/Kalibre.app). cmake --build build -- -k 0 shows every error at once. Never build while tests run; never two test runs at once. Leave build-release alone (my Mac's own Release build).
- App tests: ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "<filter>" with KALIBRE_FOLDERS set to a scratch folder, printing only "N tests passed", FAIL lines or the failure count. To run many, each alone: build/scripts/list.py and run.py (on this Mac, not in git; copy them to your scratch folder). python3 -I list.py <out> (from the repo) lists every allowed test name; python3 -I run.py <scratch> <list> <results> runs each alone in a fresh folder, 400 s at most, one line each. A full run takes about 31 minutes: run it in the background.
- A test run alone, outside its group, can fail where it passes in CI's order. Run it in its group before deciding.
- Known failures on this Mac only: "clap hosting (0199, layer 4): the test CLAP's window is a view the system embeds…"; "browser: the patches found are kept…" (the Anvil one); "plug-ins: a second scan skips what's known…" and "plug-ins: one uninstalled since it was scanned…" (they scan every real plug-in here: CI's to run); "questions: plug-ins in the rack step aside too…" and "questions: plug-in windows in the main window step aside…" (look at CI); "own hosting, VST3: apart, its own window is shown by its helper…" now and then; "stage 6 (0199, layer 2): a combo box's list…" only with KALIBRE_DRAWN_MENUS=on; "ui (0197, layer 7): the settings windows are Kalibre's own…" while AudioSwift is installed (its MIDI ports missing). With the Mac busy, now and then: "a timer's first call comes after its interval", "the Video tab's film…" and "ui (0197, layer 4): Kalibre's own combo box is clicked…", "transport: Go to End…", "coming and going (0207)…", "playing (0207)…", "clips (0212): notes, drum hits…" and "warping (0219): the Warp menu has all seven ways…". Tests built only for Linux or Windows say "0 tests passed" here: expected. Tests that play through the Mac's real sound card ("devices (0193, layer 6): …") are CI's to run.
- Tests that press keys or click in windows fail while I'm using the Mac: run them again when I say it's idle before chasing them.
- A crash: read the report in ~/Library/Logs/DiagnosticReports, or run it under lldb (lldb --batch -o run -k "thread backtrace -c 14" -k quit -- <binary> "<filter>"). If the address isn't in any loaded file, take vmmap of the running Kalibre before reproducing it and look the address up there.
- The family's devices: their repositories are KallumS's on GitHub (Engines/engines.json); python3 tools/update_engines.py says which have new commits. Change a device's own repository only when I say so. They have Kalibre's themes and fades of their own (0210): the same block, `kt_…`, in every JSFX, and a `…_look.lua` in every Lua tool.
- Bitwig Studio 6 is on this Mac too (docs/uat/2026-12-24-bitwig/measure/README.md says how it goes; ask again before controlling it).
- Fender Studio Pro 8 is on this Mac too (docs/uat/2026-12-24-studio-pro/measure/README.md; ask again before controlling it; don't install its sounds).
- The guide's pictures: KalibreRender <folder> 2, then python3 tools/guide_pictures.py <folder>. KALIBRE_RENDER_SKETCHES=1 draws only the orchestral sketch's.
- Cubase 15 is on this Mac (I've let Claude control it and Kalibre before; ask again). How its DAWproject import, exports and preferences go: docs/uat/2026-12-24-cubase/measure/README.md.
- A second build folder: configure it with FETCHCONTENT_FULLY_DISCONNECTED=ON and copies of build/_deps/*-src, or it downloads the libraries again.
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
