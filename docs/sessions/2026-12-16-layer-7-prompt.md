# Prompt: stage 6, layer 7 (16 December 2026)

The prompt the musician starts layer 7's session with, as written at the end
of layer 6's session. Paste everything below the line.

---

Start layer 7 of Kalibre's stage 6 ("JUCE gone", decision 0199): Kalibre's own start-up, message loop and menu bar, CMake making the app itself, and then JUCE's download and every KALIBRE_JUCE_* way back taken out.

Where things are:
- The code: "/Users/kal/Documents/Kalibre Share/Kalibre-git", branch claude/framework-stage-1-layer-7, pull request KallumS/Kalibre#65 (never push to main). Read CLAUDE.md first, then docs/decisions/0199-juce-gone-stage-6-design.md (its Decision, item 7, and the whole Progress, the last entry especially), docs/research/STAGE-6-PLAN-AUDIT.md (items 4 and 5 are layer 7's, section E the licences), docs/sessions/2026-12-14-juce-gone.md (its last notes and "Left, in order") and docs/framework/README.md. The last session's chat is backed up in docs/sessions/2026-12-14-juce-gone-chat-history.md, -part-2.md and -part-3.md if you need a reason or detail.
- Where it was left: layer 6 finished (Build 892 green on all three), my UAT on the Mac (docs/uat/2026-12-16/), and the UAT's fixes, each from a test that failed first, tried in the real app, then Build 893 green on the Mac, Windows and Linux. JUCE's uses left (python3 -I tools/juce_uses.py --everything): 9,706 in 289 files: Source/App 1,730, Source/Engine 1,730, Source/Framework 129, Tests/App 5,910, tools 207. So layer 7 is much more than its one-line plan: JUCE's views (juce::Component, the look and feel, the bridges), its message loop and timers, the graph's nodes on AudioProcessor, and the tests themselves are all still on JUCE.
- Two things from the UAT were seen once and not fixed: the first launch played no sound, and XO's first load took over 10 minutes. I'll try them again on a fresh copy; don't chase them unless I report them again.
- ../Kalibre-890-menus is a git worktree with an older fixed app. Leave it alone; remove it with git worktree remove only once I say I'm on layer 6's CI build or later.
- Once stage 6 is done Kalibre gets a new major version: old preferences and songs needn't keep working after it. Say so before relying on it for something, and write the choice into 0199.

What to do, in order:
1. Measure and plan first, before changing code. Split layer 7 into pieces, as layer 6 was (0199's "Layer 6 planned" list is the model), each a working Kalibre that builds and passes on all three systems. Cover at least: the views and windows still on JUCE (the bridges UiJuce, DrawJuce, JuceView, Pen's JUCE half, the look and feel, juce::Image and juce::Font, text measuring, Lua's gfx.showmenu); the message loop, timers and start-up on each system; the menu bar model; the graph's nodes and the built-in devices off AudioProcessor; plug-in hosting's JUCE leftovers (descriptions, the format manager, KALIBRE_JUCE_HOSTING); what's taken from JUCE's downloaded tree today (FLAC, Ogg, Vorbis, Opus and opusfile in Source/Framework/codecs, zlib, the VST3 SDK headers, LV2's lilv/serd/sord/sratom and JUCE's LV2 config, ARA, ysfx's graphics_view.cpp); CMake making the app (the Mac's bundle, Info.plist, icon, entitlements and signing, Windows' resources, Linux's); the test plug-ins built straight on the SDKs; the tests moved off JUCE last in each piece; the licence and notice files shipped with the .dmg, .zip and .tar.gz and shown in About Kalibre; and last, JUCE's fetch and every KALIBRE_JUCE_* switch deleted, with the CI steps and docs that mention them. Write the plan into 0199 (a "Layer 7 planned" entry with the counts), tell me in plain words what the pieces are and roughly how big, then carry on without waiting for me. Stop only for a choice that's genuinely mine (something I'd see or lose, a licence question, dropping a feature).
2. Do the pieces in order. Each: build, the core's tests (cmake --build build-core && ./build-core/KalibreTests, all must pass) and the app test groups it touches, docs, then a commit ending its first line with [skip ci], pushed. Anything kf lacks gets JUCE's exact behaviour, proved against JUCE's in a test that fails first, while JUCE is still there to compare with. Where JUCE's way is deleted, the parity tests that compared both ways keep Kalibre's half (an API move), and the framework page says what was proved before it went.
3. Docs with every piece: the part's page in docs/framework/ (from TEMPLATE.md; a new page for a new part), CHANGES.md under the day's heading, 0199's Progress, the session record's notes and "Left, in order", CLAUDE.md's "Where it was left", FEATURES.md and the user guide when what I see changes, and README.md's licence line once JUCE is gone. Kalibre Player (KallumS/Kalibre-Music-Player) follows each layer: list what it needs, don't change it unasked.
4. CI runs once, at the layer's end (the last push leaves out [skip ci]). If the layer runs over several days, ask me whether to run CI at a piece's end first. Read every job on all three systems and fix what fails. If GitHub has no Mac machine free ("not acquired by Runner"), rerun the failed jobs. Once all three are green, tell me in plain words, with the build number and where the Mac app is.
5. Then stop for me to try it. Before you stop, back the chat up (python3 -I tools/export-chat.py, as the session record says) and write me the next session's prompt the same way as this one (docs/sessions/).

How to run things:
- Build: cmake --build build (Debug Ninja; the app is build/Kalibre_artefacts/Debug/Kalibre.app). Never build while tests run; never two test runs at once. Leave build-release alone (my Mac's own Release build).
- App tests: ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests "<filter>" with KALIBRE_FOLDERS set to a scratch folder, printing only "N tests passed", FAIL lines or the failure count. Write a small script for it in your scratch folder. JUCE's way while it's still there: the KALIBRE_JUCE_* switches (grep for them).
- A test run alone, outside its group, can fail where it passes in CI's order. Run it in its group before deciding.
- Known failures on this Mac only: "browser: the patches found are kept…" (the Anvil one), "own hosting, VST3: apart, its own window is shown by its helper…" now and then, and "stage 6 (0199, layer 2): a combo box's list…" only with KALIBRE_DRAWN_MENUS=on. With the Mac busy, now and then: "a timer's first call comes after its interval" and "the Video tab's film…". Run one of those alone again before deciding.
- Only one Kalibre can run at a time. To try the real app, ask me to quit mine first, and use scratch folders (KALIBRE_FOLDERS) unless the test needs my real song or plug-ins. My settings may be overwritten, but back up ~/Music/Kalibre/Template.kalibre first if anything could touch it.
- A crash: read the report in ~/Library/Logs/DiagnosticReports. If the address isn't in any loaded file, take vmmap of the running Kalibre before reproducing it and look the address up there (that's how the UAT's quit crash turned out to be Pro-Q 4's unloaded CLAP file).
- GitHub: pushes and API calls need the sandbox off. Mid-way commits end their first line with [skip ci].

My rules (they still apply):
* Never run KalibreAppTests unfiltered; set KALIBRE_FOLDERS to a scratch folder on every run; the binary takes one case-sensitive filter.
* Never run anything matching (ignoring case) "scan opens", "every list to choose", "turned off by hand", "random settings", "input", "audio device" or "interface".
* Never run the whole "plug-ins" group or "plug-in manager".
* Don't use these filters as written: "keys" (use "keys: "), "rack" (use "rack: "), "meters", "sounds", "library", "sync", "split", "layer 6" (use "stage 6 (0199, layer 6)"), "settings", "multi-core: ", "recording".
* Don't change a test to make Kalibre pass it. A test may only change for an API move, to wait for slow CI, or to correct a test that's brand new.
* Every fix starts with a test that fails first.
* Wrap brace lists inside CHECK in parentheses.
* The Mac's sed is BSD sed; zsh doesn't split words; quote paths (they have spaces).
* Kalibre's own files go through kf::folders.
* Don't crash or stop the Kalibre I have open. Stop only programs you started.
* Ask before cancelling CI runs. Ask before downloading anything (a new library or SDK included: say what, from where, and how big).
* Commits end with "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>".
* Explain things to me in plain words. I'm a musician, not a developer.
