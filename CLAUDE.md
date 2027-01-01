# Kalibre

A DAW for Apple silicon Macs, Windows PCs and Linux (C++20, on its own framework `kf`; JUCE gone since 0199 layer 7, piece 9),
everything in one window. One branch, `main`, holds all three (0137, 0139):
what's only one system's is behind `KF_MAC`, `KF_WINDOWS` or
`KF_LINUX` (`Source/Framework/BuiltFor.h`), and CI builds and tests each.
Built for one musician, who is not a developer: explain in plain words, show
renders of what changed, and make sure every change reaches them as the CI's
`.dmg` (Actions > Build > Kalibre-macOS), on Windows its `.zip`
(Kalibre-Windows), and on Linux its `.tar.gz` (Kalibre-Linux).

## Where the reasons are

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md): the shape, how sound flows, rules easy to break. Start here.
- [`docs/decisions/`](docs/decisions/README.md): one record per choice, by number: **(0009)** is the piano roll's mouse rules.
- [`docs/FEATURES.md`](docs/FEATURES.md): what's done, what's partly done, what isn't. Keep it true.
- [`docs/USER-GUIDE.md`](docs/USER-GUIDE.md): for the musician: every function, menu, key and click, with pictures (`docs/guide/`, from KalibreRender). Change it when what they see or press changes.
- [`docs/DEVICES.md`](docs/DEVICES.md): every built-in device in detail, from the family's own READMEs (clone them from KallumS), with what differs in Kalibre.
- [`docs/sessions/`](docs/sessions/): one log per working session.
- [`docs/uat/`](docs/uat/): user acceptance tests, songs made in the real app, with its pictures (0109).
- [`docs/UPDATING-ENGINES.md`](docs/UPDATING-ENGINES.md): bringing the family's engines up to date (`tools/update_engines.py`).
- [`docs/CHANGES.md`](docs/CHANGES.md): what changed, by version; a line for every change (Kalibre is 1.1.22; 1.0.0 was 24 December 2026, 0234).
- [`docs/AGENTS.md`](docs/AGENTS.md): what AI agents can do in Kalibre through MCP (0099); add a tool there when you add one.
- [`docs/research/OWN-FRAMEWORK.md`](docs/research/OWN-FRAMEWORK.md): what Kalibre depends on, and a staged plan for its own framework in place of JUCE (stage 0, 0191, to stage 6, 0199: JUCE gone since Build 916).
- [`docs/framework/`](docs/framework/README.md): the framework's manual, a page for every part of `kf` and where to look when something breaks; [`benchmark.md`](docs/framework/benchmark.md) for KalibreBench's numbers.

Write to all of them when something changes.

## Where it was left

9 December: ideas from an orchestral DAW (`docs/research/ORCHESTRAL-DAW.md`) built in Kalibre's way, decisions 0157-0168:
small note tools, note colours and chord tones, playable ranges, who
doubles a note, the harmony lane, dynamics from CC1, clean MusicXML, runs,
track presets, Tidy by Name, the library database, the export queue (stems
that add up, seamless loops), Half Time and Quick Sample Record, loading
and freezing as needed, agents building templates; then a UAT song made
with them (0169) and the musician's answers to it (0170: Keep Loaded, the
queue's buttons stay put, the piano roll follows notes), the Run tool
(0171) and FX tracks (0172), each FX clip with its own automation and a
chosen run's ends dragged with Select (0173), and Import DAWproject
Tracks… (0174), up to 5000 tracks (0175), a folder gathering its family's tracks (0176),
Play Chords (0177), and on 10 December giving chosen notes to tracks (0178)
articulations by note length (0179) and Context Quantise (0180), and
every export in one window, File > Export… (0181); then sampler players'
patches in the browser, researched (what SINE, Kontakt, UVI, Engine and
the orchestral DAW keep); then, on the musician's Mac, SINE's map from its own state
and a test of loading an .nki into Kontakt two ways (0182), and the browser's
Patches tab, every SINE, Kontakt and Engine patch a click from a track (0183),
each with its own articulation map once linked (0184).
All merged into `main` by pull request KallumS/Kalibre#49. Then, from the
musician trying them: the Plug-ins and Patches tabs ordered by developer,
with favourites and the Sounds tab's orders, and the Articulation Manager's
Import Folder… (0185), and the other DAW's name taken out of the repo
(it's "the orchestral DAW", `docs/research/ORCHESTRAL-DAW.md`); Build 471's
Kontakt window crash and uninstalled plug-ins forgotten (0186); on 11
December, patches kept as plug-ins are, Engine's libraries from its own
list (no more Photos question) and Build 473's Kontakt drop crash (0187);
DAWproject tracks imported unchosen, several at once, turned off when
asked (0188); File > Import…, every import in one window (0189); and three
tests that failed now and then on CI's Mac made to wait (Builds 482, 488).
All merged into `main`, the last by KallumS/Kalibre#57; Build 489 passed on
all three systems. Then Build 489's SINE crash, browser tracks loaded at
once and Kontakt's drop on its own view (0190), on `claude/browser-tracks-load-sine-state`.
The last session's record says what was done, what needs trying by hand,
and where it stands: [`docs/sessions/2026-12-11.md`](docs/sessions/2026-12-11.md).
Read it first (and the "To try on the Mac" lists in it and in
[`docs/sessions/2026-12-10.md`](docs/sessions/2026-12-10.md)).
Kalibre Player (KallumS/Kalibre-Music-Player) is the player made from Kalibre;
fixes Kalibre learns may be its too.

Kalibre's own framework, in place of JUCE: the plan
(`docs/research/OWN-FRAMEWORK.md`) and stage 0 (0191: KalibreBench,
`kf::folders`, the manual in `docs/framework/`);
stage 1, plug-ins apart (0192: layer 1, `kf::apart`, and layer 2, the helper and
stand-in, `PluginApart`, proved by phase cancellation against JUCE's way; layer 3, its window,
the helper's kept over Kalibre's place for it; layer 4, crashes: the message
line, Load Again, the helper's report; layer 5, speed: the graph's threads
lend a helper's wait to other work, `kf::apart::whileWaiting`, and helpers join the Mac's
audio workgroup; one helper each, the musician's choice), merged by
KallumS/Kalibre#62, with the Transient Shuffler test fix; then layer 6,
Kalibre's own VST3 and AU hosting (`Vst3Host`, `AuHost`, off unless
`KALIBRE_OWN_HOSTING`), proved with a test plug-in the build makes, on
`claude/framework-stage-1-layer-6` (KallumS/Kalibre#64);
its record is [`docs/sessions/2026-12-11-framework.md`](docs/sessions/2026-12-11-framework.md).
Then stage 5b, Kalibre's own window (0197), on `claude/framework-stage-1-layer-7`
(KallumS/Kalibre#65): all seven layers done (layer 2's last, 14 December:
the rack, the toolbox and the main window's frame, `MainView`; layer 7,
switching over: the settings windows, Battle Pass, every plug-in's own
window, `kal::PluginWindow`, the main window with the browser,
`kal::MainWindow`, and the toolbox in a pop-up, `Window::setPopup`);
JUCE's window side 664 uses (`tools/juce_uses.py --ui`). Its
record, with what's left and what to try on the Mac, is
[`docs/sessions/2026-12-13-window.md`](docs/sessions/2026-12-13-window.md).
After stage 5b, the musician said (14 December): go straight on to stage 6
(JUCE gone) and then the full UAT, no check-in between. Stage 6 begun the
same day (0199): measured (`tools/juce_uses.py --everything`, 12,096 uses),
the Mac's own sound and MIDI devices on by default; its record is
[`docs/sessions/2026-12-14-juce-gone.md`](docs/sessions/2026-12-14-juce-gone.md).
By 15 December layers 1 to 5 were done (Kalibre's own devices, graph,
hosting with LV2 and LADSPA, windows, menus drawn on Windows and Linux,
file panels, drawing types) and layer 6 to piece 7 (maths, clock, locks,
streams and zips, network and OSC, timers and settings, the engine's text
and files). The plan was audited
([`docs/research/STAGE-6-PLAN-AUDIT.md`](docs/research/STAGE-6-PLAN-AUDIT.md)),
and the musician chose: **the full UAT before layer 7**, which removes
JUCE's fetch and every `KALIBRE_JUCE_*` way back. Finish layer 6, then stop
for it (the musician will wait for layer 6 to be finished, 15 December).
Build 890 passed on all three. On 16 December layer 6 was finished:
piece 7's app and tools on kf (the library scan on kf's own walk, JUCE's
rule for links; what's left of JUCE's text and files in the app is at
JUCE parts still there). Layer 6's CI run, Build 892, passed on all
three; the UAT followed on the Mac the same day
([`docs/uat/2026-12-16/`](docs/uat/2026-12-16/README.md)): most of it
works, and its fix list (plug-ins' panels blank in the rack with
Kalibre's own windows, a crash on quitting with one shown, and the rest)
came before layer 7, and was fixed the same day (the rack's plug-ins
drawn, the quit crash, which was Pro-Q 4's CLAP file unloaded, ⌘W in
Battle Pass, the Audio tab, tips, an open menu), each from a test that
failed first, and Build 893 passed on all three; two found once (the
first launch's silence, XO's slow first load) are to try again on a fresh
copy. Layer 7 began the same day, from
[`docs/sessions/2026-12-16-layer-7-prompt.md`](docs/sessions/2026-12-16-layer-7-prompt.md),
planned in nine pieces in 0199: pieces 1 to 4 done (the libraries JUCE
carried kept in `ThirdParty/`, `KF_MAC` and CMake making the app,
Licences.txt and About Kalibre's Licences…, the test plug-ins written on
the formats' own interfaces, `Tests/Plugin/Own`; CI's Build 894 found
their version and Linux's run loop, fixed; Build 896's Linux crash, the
test plug-in's thread, fixed), piece 5a (the MIDI message, sequence and
file, the envelope and the sound helpers as kf's), and piece 5b's devices
(Kalibre's own device manager and Audio tab, compared with JUCE's; the
chosen card kept in Audio.xml; `KALIBRE_JUCE_DEVICES` gone), and on 17
December piece 5c's steps 1 to 4 (every device Kalibre's own
`DeviceInstance`; the graph holds them and is no longer JUCE's, JUCE's
answers kept as files in `Tests/App/References/graph/`) and step 5's
parts 1 to 3 (the app's sound in Kalibre's own buffers; every device's
window Kalibre's own `kal::DevicePanel`, proved against JUCE's editor, the
rack's strip for a device now `RackPanel`; ARA started from the device),
and part 4 (the app asks the device; Kalibre's own channel set,
`kf::audio::ChannelSet`; a plug-in apart's helper plays the device; JUCE's
view of a device out of the app, the tests' own until piece 8, and
Kalibre's own list of a device's controls, `editors::GenericPanel`),
and step 6 (no JUCE in the VST3, AU and CLAP hosts but the VST3 window's
frame; Kalibre's own message-thread lock, `kf::messages::MessageThreadLock`),
and on 18 December step 7 (JUCE's hosting for the tests out of Kalibre,
the test program's own in `Tests/App/JucePlayed.h`) and step 8 (Kalibre's
own ARA document model, `kal::ara`, JUCE's ported) and step 9 (no app
file includes JUCE's plug-in module; LV2's own descriptions built in,
`Lv2Bundles.h`), which ended piece 5c; then piece 6, the views, from
[`docs/sessions/2026-12-18-piece-6-prompt.md`](docs/sessions/2026-12-18-piece-6-prompt.md),
planned in eleven steps in 0199: step 1 (JUCE's windows gone), step 2
(JUCE's menus gone; the menu bar on Windows and Linux Kalibre's own,
`kf::ui::MenuBar`) and step 3 (JUCE's file panels gone; Kalibre's own
drawn one on Linux without kdialog or zenity, `kf::ui::FileBrowser`)
done on 18 December, and step 4 (every device's window a
view of Kalibre's own, `kal::DevicePanel`, its limits and corner
`kf::ui::BoundsConstrainer` and `ResizableCorner`, and the list of a
device's controls on Kalibre's own tree, `kf::ui::TreeView`, each proved
against JUCE's), and step 5's first three parts (a view's transform,
`View::setTransform`, proved against JUCE's; a plug-in's own window cut
and shrunk by Kalibre's window, `Hosted::cutTo`, the rack's clip a view
of Kalibre's own; a plug-in apart's helper's window Kalibre's own,
`Options::bare`), 5d (JUCE's clip and the tests' JUCE editor out of
Kalibre's windows), step 6 (Windows' film on Media Foundation, first tried
by CI) and step 7 (`kf::draw::Image`, PNG on Kalibre's own zlib, the
plug-in pictures and the Lua font atlas on it; the rest of the pictures
move with JUCE's drawing in steps 8 and 9); on 19 December step 8 (every
word measured by each system's own, `kf::draw::systemMeasurer`, held to
JUCE's shaper), step 9 (Lua's and JSFX's drawing Kalibre's own), step 10
(drag and drop), and step 11 begun: Kalibre's own screens
(`kf::ui::screens`), curves (`kf::draw::Shape`, JUCE's `Path` ported),
`Pen` on Kalibre's types alone, and the theme's look Kalibre's own (its
JUCE half `theme::JuceLook`), with tabs measured as JUCE did
(`kf::draw::asShaped`), and `UiJuce` split (`Uikf.h` Kalibre's half,
`UiJuce.h` the tests' JUCE half), the theme's controls and `Theme.h`
without JUCE, the system's clipboard Kalibre's own
(`kf::ui::systemClipboard`), the app's set-up (`uikf::setUpSystem`),
`MainView` apart from its JUCE carrier `MainComponent`, and from tests
that failed first, Shift-clicks seen in Kalibre's own windows, a plug-in
apart's window raised on every press, and the Morph's and splits'
windows a step along from Kalibre's (`Window::activeWindow`); each
proved against JUCE's; then the JUCE half in files of its own
(`EditorsJuce.h`, `OwnTypesJuce.h`), MIDI in on Kalibre's own message,
`kf::OwnedArray` (JUCE's ported, `docs/framework/containers.md`),
`kf::folders` giving `kf::File`, crash reports' times `kf::Time`,
Kalibre's own resampler (`kf::dsp::LagrangeInterpolator`, to the bit),
and `using namespace juce` out of 77 files (`tools/nojuce.py` checks a
file builds without JUCE), JUCE's includes out of Kalibre's headers;
then piece 7, Kalibre's own application and message loop on each system
(`kf::app`, docs/framework/app.md: no `JUCEApplication`, JuceLook or tip
window in the app), proved against JUCE's loop; and piece 8 planned in
five steps in 0199 and begun (the tests' waits, posts, clock and sleeps
on kf's; `Tests/App/JuceForTests.h` for the tests that still use JUCE),
its step b, parity tests on JUCE's answers kept in `Tests/App/References/`
(per system where they differ), done to the threads, timers, network,
settings files and film on 20 December, then steps c and d (every app
test without JUCE, JUCE's answers kept, `Tests/App/Answers.h`) and e (the
test program, KalibreRender and KalibreBench on Kalibre's own loop and
windows, JUCE's half out of the app into `Tests/App/JuceSide/` until piece
9 deletes it; all allowed tests run in a no-JUCE build, `build-nojuce`),
which ends piece 8; then on 20 December piece 9: JUCE's answers recorded
on all three systems by Builds 910 to 915, then JUCE's fetch, the tests' JUCE side
(`Tests/App/JuceSide/`, `KALIBRE_TESTS_ASK_JUCE`) and JUCE's made test
plug-ins deleted, `tools/juce_uses.py --everything` at 0; Build 916, the
first CI run without JUCE, failed on all three and its findings are fixed
(0199's Progress, "Build 916"), then Builds 917 and 918's, and Build 919
(21 December) passed on all three: layer 7, and stage 6, done (Build 920
too, without shine). Then the
musician's order after stage 6 (20 December): the plan checked against
what was done (`docs/research/STAGE-6-PLAN-AUDIT-2.md`, and what it found
mended: Windows' sharp drawing, the notices, the JUCE half's dead hooks,
the pages, Ogg tags read as UTF-8); shine replaced by Kalibre's own MP3
encoder, its bytes exactly (0200, shine no longer downloaded); the
libraries JUCE left and nlohmann/json looked at (the musician's choice
what to do, in the session record); JUCE's DSP, OSC and video parts
confirmed Kalibre's own; Signalsmith Stretch kept (its newest), Kalibre's
use of it mended (Spectral sounds came 60 ms late, 0022). What
Kalibre Player needs is in `docs/research/KALIBRE-PLAYER-NEEDS.md`. Then,
21 December, the musician's answers: the libraries JUCE left updated
(zlib 1.4, LV2's newest), nlohmann/json kept, and Kalibre and all the
family's devices under the GNU GPL v3 (0201): every part first written
after JUCE's code written again in 11 steps, each held to the same tests
and JUCE's kept answers; FLAC, Ogg, Vorbis, Opus, zlib and the VST3 SDK
their makers' own files again (Vorbis with two marked changes of
Kalibre's); the test plug-in's Audio Unit on Apple's SDK 1.4.0; then
`LICENSE`, About and `Licences.txt` the GPL v3, and the six family
repositories that were AGPL (Audio Drawer, Waveshape Drawer, Audio Gen,
Good Idea, Filter Drawer, EQ Drawer) moved to it. The musician merged
#65 into `main` on 21 December; work goes on on `claude/uat-gpl-v3`, begun
with a test's fix for Windows (Build 932). The UAT, begun on Build 933,
found Kalibre's own look missing from the real app since Build 905 (piece 7
took it out of the app's start; tests and pictures make their own, so
nothing showed it): the main window makes it now, and with it About
Kalibre's crash, the ring on a question's main button and Apple's Audio
Units' windows were mended. Build 935 passed on all three and its UAT was
done on 22 December ([`docs/uat/2026-12-22/`](docs/uat/2026-12-22/README.md)):
eight findings, the first seven fixed the same day, each from a test that
failed first (Kontakt's window and its crash on quitting, MP3s 1 dB loud,
XO tiny in the rack, a false "Edited", agents' Ogg, an AU's knobs). Then
every installed plug-in, 415, opened one at a time with
`tools/each_plugin.py` (its scaling, and taken out without a crash), and
what it found mended
([`docs/uat/2026-12-22/PLUG-INS.md`](docs/uat/2026-12-22/PLUG-INS.md)). Then the
speed work's first part: silent plug-ins rest (0202) and the engine's own
work on silent and still tracks cut (0203), measured with loading as
needed on and off, as it changes every number; its second, tracks nobody's
touching played ahead of the block (0204); its third, cheaper automation
(0206). Then, asked for on the way, every
device in the theme's own colours and no line under a chosen button (0205). Next, the
musician's order (21 December): hundreds
of tracks at a low buffer (done, 0202 to 0204 and 0206); styling and animations together, on one panel first
(0207: done in every panel, `kf::ui::Motion`, `theme::style` and `Lively.h`, everything that comes and goes, and what's playing lighter; to try on the Mac); per-note expression for CLAP
and VST3 (0208: done, `kf::midi::PerNote`, tried on Serum 2); then declarative views, a panel at a time (0209: `kf::ui::Declared`, `Source/App/Parts.h`; done for the settings windows, the browser, the mixer and the device rack; the rest left as they are, 0209 says why); staying in C++
(`docs/research/OWN-FRAMEWORK.md`, "After JUCE"); then the devices' own repositories (0210: done, pushed on 22 December; the scripts have the themes and fades of their own for REAPER, and Kalibre tells them, `kt_host`, that it does both), then dead code pruned (0211: done, Kalibre's and the devices', pushed). 23 December: a full UAT of Build 946 with a song (`docs/uat/2026-12-23/README.md`), clips and track colours (0212), the browser's maps (0213, `Source/App/GalaxyMap.h`), then all thirteen of the UAT's findings fixed (0214; EQ Drawer, Waveshape Drawer and Reese Basser rest too, 0202), and stronger track colours, chosen by the musician, lighter in dark themes (all black on them) and deeper in the light one (all white), with the maps in the theme's (0215), a Notepad device (0216) and track presets by a right-click and in the browser (0217), then sample rate conversion written again, with Repitch and long files mended (0218), and Beats, Voice and Texture, three more ways to warp (0219), then what a review of the whole code found, all fixed (0220: what can't be saved is said, whole MIDI files, the sustain pedal, a broken plug-in silenced, quick edits with heavy plug-ins, the long functions in parts, memory and thread checks on GitHub; the musician's other repositories too, a pull request each), all to try on the Mac; then a UAT of the audio and every export (`docs/uat/2026-12-23-audio/README.md`: 22 findings, all fixed, 0221), with three things each off until turned on: random names for new tracks (0222), the chosen track taller (0223) and Predictive MIDI in the piano roll (0224, `Source/Core/Predict.cpp`). 24 December: what that UAT left out measured (its report's part two: findings 23 to 35, none fixed until the musician chooses), and Build 952 begun, its Mac part on "macos-26"; Kalibre compared with Cubase 15 (`docs/uat/2026-12-24-cubase/README.md`), and the DAWproject's nine faults it found mended and tried there again (0225); then with Bitwig 6 (`docs/uat/2026-12-24-bitwig/README.md`: the same sound, four DAWproject faults of its own, mended and tried in both: Export has a DAWproject for Cubase and one for the others, 0227); part two's thirteen findings all mended (0228); and with Fender Studio Pro 8 (`docs/uat/2026-12-24-studio-pro/README.md`: the same sound, every program's spectrum the same, their own DAWprojects brought back into Kalibre; eight findings, all mended, 0229), Build 957 passed on all three with the audio UAT's exact checks repeated on its app, and every picture in the guide taken again (`tools/RenderSketch.h`, `tools/guide_pictures.py`). Then the Start Screen (0230), every message short and impersonal (0231), chords and keys found anew and from audio (0232; in Midi Suggester, Midi Variator, Miderator and Noterator too, a pull request each), a chord typed over a detected one changing the music (0233), and detection compared with Cubase, Studio Pro and Bitwig (`docs/uat/2026-12-24-chords/README.md`); then Kalibre made version 1.0.0 (0234), with a samples drive that's away remembered (0094 amended) and a DAWproject's message naming the versions left out (0225 amended). Build 962 passed on all three, and the musician merged #66 into `main` and released `v1.0.0` the same day. Then 1.0.1 (0235) and 1.0.2, headers as wide as wanted, what a DAWproject has no settings for, loud bursts silenced (0236 to 0239), merged by #67 and released on 27 December; 28 December, on `claude/after-1.0.2` (KallumS/Kalibre#68): Kontakt and SINE Player given the instruments their tracks are named after (1.0.3 to 1.0.5, 0240 to 0242), then 1.1.0, the Theme Manager and Theme Creator (0244) and twenty themes, carried to the devices, Kalibre Player and KalibreOS (0243, 0245); Build 974 passed on all three, and #68 was merged and `v1.1.0` released the same day. 29 December, on `claude/after-1.1.0`: 1.1.1, nothing lost on the way (0246: exports, autosaves, Save As), from another review the musician asked for, then a UAT of saving, autosaving and loading (`docs/uat/2026-12-29-saving/README.md`), its faults all fixed (0247), then a second review's nine, fixed before its release (0248: archives, stems, long MIDI takes, relinking); #70 merged and `v1.1.1` released the same day. The session record's
"Left, in order" says the rest.
Build 890's Mac menu bar held only the Kalibre menu (fixed, ee5b3ca; a
fixed app of 890's code is in `../Kalibre-890-menus`, removed once the
musician is on layer 6's CI build).
This chat is backed up in
`docs/sessions/2026-12-14-juce-gone-chat-history.md`, `-part-2.md` and
`-part-3.md`, then layer 7's in `docs/sessions/2026-12-16-layer-7-chat-history.md`
and `-part-2.md` (to 18 December, piece 5c's end), then piece 6's in
`docs/sessions/2026-12-18-piece-6-chat-history.md` (to step 5c) and
`-part-2.md` (step 5d, step 6's Windows film, step 7's pictures), then
`docs/sessions/2026-12-19-step-8-chat-history.md` (steps 8 to 11),
`-part-2.md` (step 11 continued) and `-part-3.md` (step 11's end, piece 7,
piece 8 begun, CI at piece 7's end), and `-part-4.md` (piece 8, steps b
to e), `-part-5.md` (piece 9 to Build 916) and `-part-6.md` (layer 7's
end, Builds 917 to 920, and the after-stage-6 order), then
`docs/sessions/2026-12-21-gpl-v3-chat-history.md` (the libraries, the
GPL v3 rewrite and the switch) and `docs/sessions/2026-12-22-uat-chat-history.md`
(the UAT).
The work after the UAT is in `docs/sessions/2026-12-22-after-uat-chat-history.md`,
and the devices' repositories and the dead code in `docs/sessions/2026-12-22-devices-repos-chat-history.md`.
23 December's UAT, clip colours and maps are in `docs/sessions/2026-12-23-uat-colours-maps-chat-history.md`.
The audio UAT and its fixes are in `docs/sessions/2026-12-23-audio-uat-chat-history.md` and `-part-2.md`.
The comparisons with Cubase, Bitwig and Studio Pro are in `docs/sessions/2026-12-24-cubase-chat-history.md`.
1.0.1 to 1.1.1, with the themes and the two reviews, is in `docs/sessions/2026-12-31-after-1.0.2-chat-history.md`.
MIDI Production Center's review, the busy Mac's tests and 1.1.10 are in `docs/sessions/2027-01-01-midi-production-center-chat-history.md`.
The keys of the Drawers and the other JSFX devices (0251, pull request 88) are in `docs/sessions/2027-01-01-jsfx-keys-chat-history.md`.
AutoCC 1.7 and the pedal fix in Auto (0060, pull request 89) are in `docs/sessions/2027-01-01-autocc-chat-history.md`.
The next session starts from [`docs/sessions/2026-12-24-after-1.0.0-prompt.md`](docs/sessions/2026-12-24-after-1.0.0-prompt.md): what was left after 1.0.0, and the musician's rules; what came after it is at the top of the session record's "Left, in order".

## Working in it

```sh
# the core and its tests: seconds, no JUCE
cmake -B build-core -G Ninja -DKALIBRE_BUILD_APP=OFF && cmake --build build-core && ./build-core/KalibreTests
# everything (fetches the CLAP SDK, Signalsmith Stretch and the libraries in cmake/App.cmake)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build
xvfb-run -a -s "-screen 0 1600x1000x24 -extension MIT-SHM" ./build/KalibreAppTests_artefacts/Debug/KalibreAppTests
xvfb-run -a -s "-screen 0 1600x1000x24 -extension MIT-SHM" ./build/KalibreRender_artefacts/Debug/KalibreRender renders 1
```

- Look at a render after any drawing change (0023).
- Before CI, check Windows' and Linux's parts build: `tools/other_systems.py` (on the Mac, without their own headers), and `tools/std_includes.py` (standard headers Windows doesn't bring in by the way), and `tools/macro_hashes.py` (a `#if` inside a `CHECK`'s brackets, which only Windows refuses), and `tools/argument_order.py` (a call that gives something away in one argument and reads it in another: the Mac's compiler goes left to right, the other two don't).
- Drive the real app headless: `Xvfb :99`, `DISPLAY=:99`, `xdotool` (mousedown, several mousemoves, mouseup), `import -window root`.
- Linux needs: ladspa-sdk libjack-jackd2-dev libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxcomposite-dev libxi-dev libgl1-mesa-dev libcairo2-dev libpango1.0-dev.
- The Mac app is built and tested on CI. CI runs once a layer is
  finished, not on every push (the musician's choice, 14 December):
  commits in the middle of a layer end their first line with `[skip ci]`
  and are still pushed early; the layer's last push leaves it out, and
  then its run is checked. One run per push: the working branch is built
  by its pull request only (`.github/workflows/build.yml`).
- **`main` and one working branch**, the musician's way (11 December): all
  work goes on the one branch and its one pull request, whatever it is
  (`claude/after-1.1.1` today), not a branch per piece. It's
  deleted once merged, and a new one made only when there's something to
  build (the musician's choice, 28 December).
- When fixing a bug, have a test fail first. Commit and push early.

## Rules

- **Kalibre is 1.1.22, and each update raises the last number** (0234): `KALIBRE_VERSION_NUMBER` in
  `CMakeLists.txt`, nowhere else. An update is a finished piece of work that changes the app and is
  built for the musician; commits on the way, and pages or tests alone, don't raise it. The first
  two numbers change only when the musician says so. 1.0.0 was released on 24
  December 2026; the next is 1.1.23 (1.1.21 is on an open branch; there is no 1.1.16). Add every change's line to `docs/CHANGES.md`, under its version's heading.
  The build's number (CI's run, `KALIBRE_BUILD`, 0 on a computer of its own) is told beside it.
- **"1.0.0" to "1.9.0" in pages from November 2026 are an earlier numbering**, headed "Early" in
  `docs/CHANGES.md` (0136, 0145): never read them as today's versions, nor write "Early" on a new one.
- **A release** is a tag `v<version>` on `main` (`v1.0.0`), the version in `CMakeLists.txt` (CI stops
  if it isn't): CI builds it and attaches Kalibre-macOS.dmg, Kalibre-Windows.zip and
  Kalibre-Linux.tar.gz to "Kalibre 1.0.0". This session's GitHub access can't push tags, so the
  musician makes the release (Releases > Draft a new release, tag `v…`, target `main`).

- **No JUCE in `Source/Core`.**
- **Every part of the framework (`Source/Framework`, `kf`) has its page in
  `docs/framework/`**, from `TEMPLATE.md`, changed in the same pull request
  as the code (0191). The musician's aims for it are at the top of
  `docs/framework/README.md`: nothing lost or worse than with JUCE (a part
  replaces JUCE's by default only when its parity list is all green),
  hundreds of tracks, heavy automation and modulation, a window that
  answers within a frame, rock-solid stability.
- **Kalibre's own files through `kf::folders`** (0191), never
  `getSpecialLocation` itself, so tests and the benchmark can't write the
  musician's real ones.
- **The audio thread doesn't allocate or lock**: data goes through `Swap`.
- **Where signals meet, sum at 64 bits** (0081); what should leave sound untouched is proved by a cancellation test (`Tests/App/TestNeutral.cpp`). Don't change a test to make Kalibre pass it.
  The graph's nodes play on several threads at once (0078): nothing a
  processor touches may be shared with another node, unless it `runsAlone`.
- **A gesture is one undo step**: views show a drag and call `Controller::apply` once.
- **Every colour from `Theme.h`**, read when drawing (themes change it, 0132), every word 7:1 in every theme, greys R < G < B in the first, the accent only for "on", red never for words.
- **Nothing important at the bottom of the window** but the transport, which the musician asked for there (0095); messages in the message line, at the top, which stays until dismissed.
- **No extra windows for the music** (0002): ask with `ui::present`, show in the lower zone or the browser. Settings and preferences may have a window of their own (0002 amended, e.g. the Plug-in Manager, 0047).
- **The piano roll's mouse rules are the user's** (0009): don't change them without asking.
- **Keys and places on screen through `ui::words()`** (0129): Option-click is Alt+click on Windows and Linux, the Finder File Explorer or the file manager (0139).
- Words on screen follow Apple's writing guidelines: Title Case on buttons and menus, an ellipsis when more input follows, "click", no "we".
- **Messages are short and impersonal** (0231): what happened, then what to do; a question in a few words ("Save project?"), its buttons saying what they do. No asides, no apology, nothing chatty; names, numbers and menu paths stay.
- **Chord and key finding is changed here first** (0232), scored with the songs in `../Chord tests`, then copied to Noterator, Miderator (`ChordFinder.*`), Midi Suggester and Midi Variator (Lua), and Midi Suggester's copy back into `Engines/`.
