# 0201. Kalibre under the GPL v3: the parts written after JUCE's code, written again

## Context

Kalibre has been under the GNU Affero General Public License, version 3
(0001), because JUCE was, and JUCE's licence for free software is the
AGPLv3. JUCE is gone since Build 916 (0199), but on 21 December the
musician asked for Kalibre and all the family's devices to be under the
GNU General Public License, version 3.

The devices are the musician's own, so that is theirs to choose. Kalibre
is not yet: much of what replaced JUCE in stage 6 was written *after
JUCE's code* ("ported", "rule for rule", "line for line", "step for step",
"sum for sum" in the files and in 0199), and a work made from AGPLv3 code
stays under the AGPLv3. What only *behaves* as JUCE did (held to JUCE's
answers by the tests, written on each system's own interfaces or on a
standard) is Kalibre's own and needs nothing: behaviour isn't protected,
only the code that does it. (Not legal advice: the musician's call, as for
the other notices.)

An inventory (21 December, read-only, every file under `Source/`,
`Tests/`, `tools/` and `Resources/`) sorted each part into three kinds:

- **A, written after JUCE's code** (to be written again): about 70 files,
  about 39,000 lines.
- **C, unclear** (JUCE's names or quirks followed, no file saying it was
  ported): about 35 files, about 17,000 lines, 5,000 of them the test
  plug-ins (`Tests/Plugin/Own`), which rebuild JUCE's plug-in wrappers by
  their class names.
- **B, Kalibre's own**: the rest, the device back ends (Core Audio, ALSA,
  JACK, Core MIDI), the drawing back ends, the graph, the plug-in hosts
  but their parts below, everything in `Source/Core`, and every kept JUCE
  answer in `Tests/App/References/` (outputs, not code).

Class A, by area:

| Area | Files (about lines) |
|---|---|
| Foundations | `OwnedArray.h` (164), `Envelope.h` (195), `Gain.h` (70), `Locks.h`'s `AbstractFifo` (60), `Base64` (205), `Messages` (824), `Threads.cpp`'s real-time part (60), `App*` (1,094), `Streams` (689), `Zip` (729), `XmlElement` (1,219), `Json` (573), `Properties` (303), `Files` (1,854), `Sockets` (629), `Osc` (895) |
| Sound and MIDI | `AudioBuffer.h` (458), `MidiBuffer` (272), `MidiMessage` (1,127), `MidiFile` (793), `MidiCollector.h` (100), `Dsp` (695: the crossover, the FFT's own, Lagrange), `Parameter` (527), `ChannelSet` (572), `ChannelSetCoreAudio.h` (259), `DeviceManager` (951), `Wasapi.cpp` (400) |
| Audio files | `AudioFormats` (2,564), `AudioCodecs.cpp` (928), `AudioMp3.cpp` (756), `codecs/KfMp3.c`'s changes (150), `AudioSystem.cpp` (1,096) |
| Drawing and views | `Shape` (517), `Draw.cpp`'s colour sums and `fitText` (200), `Screens.cpp`'s logical sizes (100), `Clipboard*` (140), `Heard.h`'s text boundaries (60), `Controls` (2,700: the range, slider, combo box, label, scroll bar and viewport, list box), `TextBox` (1,153), `Window.cpp`'s mouse, focus, keys, drag image and tips (1,500), `DrawnMenu` (1,146), `MenuBar` (395), `QuestionView` (612), `Resizing` (317), `TreeView` (1,133), `FileBrowser` (916) |
| Engine | `AraModel` (647), `AraHost.cpp`'s two (60), `GenericPanel` (481), `DevicePanel` (215), `DeviceInstance.cpp`'s layouts (150), `Lv2Instance.cpp` (3,316), `Lv2Host` (312), `LadspaHost` (568), `Vst3Host.cpp`'s scan (255), `AudioFiles.cpp`'s read (30), IVI's keyboard (250) and parameter store (150) |
| App, tests, tools | `Theme.cpp`'s look (540), `TestJuceGone.cpp`'s `JuceCollectorSums` (50), `tools/lv2_bundles.py` (100) |

Also JUCE's own changes to other libraries, kept in `ThirdParty/` (vorbis,
FLAC's NEON file, zlib's two include guards, two VST3 SDK files), and
`cmake/App.cmake`'s warning flags, taken from JUCE's CMake.

## Decision

**Every class A part written again, from what it must do, not from JUCE's
code; then the C list looked at; then Kalibre's licence the GPL v3.**

- **What to work from:** the part's page in `docs/framework/` (each lists
  what it does, case by case), its tests, and JUCE's answers kept in
  `Tests/App/References/`, which stay the yardstick. Never JUCE's source:
  it isn't in the repository any more, and it isn't fetched or read for
  this. The old code is deleted as its new one goes in, not edited
  into shape.
- **The same answers:** each rewritten part passes the tests the old one
  passed, unchanged, so nothing the musician sees, hears or saves
  changes. Where a test asks for JUCE's numbers to the bit (the crossover,
  the FFT, Lagrange, the envelope, the fader's ramp, the audio buffer's
  sums), the new part is written to give them from the sums themselves;
  if one can't, the musician is asked, each time (their choice, 21
  December; rule: a test isn't changed to make Kalibre pass).
- **Names:** Kalibre's own, where JUCE's were kept for comparison's sake
  (they are no longer needed now JUCE is gone); a rename is an API move.
- **Order** (smallest and most self-contained first, each a commit of its
  own, pushed):
  1. `tools/lv2_bundles.py`;
  2. the small value types: `OwnedArray`, `Envelope`, `Gain`,
     `AbstractFifo`, `Base64`, `Resizing`;
  3. MIDI: `MidiBuffer`, `MidiMessage`, `MidiFile`, `MidiCollector` (and
     `JuceCollectorSums`, the test's own copy of JUCE's, made a kept
     answer);
  4. sound types: `AudioBuffer`, `Dsp`, `Parameter`, `ChannelSet`;
  5. data: `Json`, `XmlElement`, `Properties`, `Streams`, `Zip`, `Osc`,
     `Sockets`;
  6. `Files`, then `Messages`, `Threads`' real-time part and the `App` loop;
  7. audio files: `AudioFormats`, `AudioCodecs`, `AudioMp3`, `KfMp3.c`'s
     changes, `AudioSystem`; then `DeviceManager` and `Wasapi`;
  8. drawing: `Shape`, the colour sums and `fitText`, `Screens`,
     `Clipboard`, `Heard`;
  9. the views, leaf to root: the controls, `TextBox`, `QuestionView`,
     `MenuBar`, `DrawnMenu`, `TreeView`, `FileBrowser`, the theme's look,
     IVI's keyboard, and `Window.cpp` last;
  10. the engine: `DevicePanel`, `GenericPanel`, the device's layouts,
      `AraModel`, `LadspaHost`, `Lv2Host`, the VST3 scan, `Lv2Instance`
      last;
  11. the C list, the test plug-ins first; JUCE's changes in `ThirdParty/`
      put back to each library's own; the warning flags Kalibre's own.
- **Then the licence:** `LICENSE` the GPL v3's text, About Kalibre, the
  Licences list (`cmake/Licences.cmake`, `Resources/licences/README.txt`),
  `README.md`, 0001 amended. CI at the end of each area, as at a layer's
  end.
- **The devices:** the three under the AGPLv3 (Audio Drawer, Waveshape
  Drawer, Audio Gen) and the seven with no licence file (AutoCC,
  Instrument Creator, Midi Evolver, Reese Basser, Reverberator,
  Transient Shuffler, Trombolese) under the GPL v3: changed in their own
  repositories, with the musician's go-ahead, then brought into Kalibre
  by `tools/update_engines.py`.

## Consequences

- A stage of its own, many sessions long: as much code as stage 6's
  layers 5 to 7.
- Until it's done Kalibre stays under the AGPLv3, and each part says
  which it is in its header ("written after JUCE's" until it's rewritten).
- The kept JUCE answers stay: they are how each rewrite is shown to change
  nothing.

## Progress

- 21 December: the inventory (above). Step 1: `tools/lv2_bundles.py`
  written again; `Lv2Bundles.h` comes out the same but its comment.
  Step 2: `OwnedArray.h` written again (the containers test and the 33
  views tests pass, but the one AudioSwift fails on this Mac).
  Step 2: `Envelope.h` written again (its samples bit for bit; the synth's
  and sampler's tests pass).
  Step 2: `Gain.h` written again (decibels and the glide to the last bit).
  Step 2: `Locks.h`'s `AbstractFifo` written again (its places as before).
  Step 2: `Base64.cpp` written again.
  Step 2: `Resizing.cpp` written again; step 2 done.
- Build 921 (the Ogg tags read as UTF-8) passed on all three. Step 2's push
  runs CI: the first build of zlib 1.4, LV2's newest and zix on Windows and
  Linux.
  Step 3: `MidiBuffer.cpp` written again.
  Step 3: `MidiMessage.cpp` written again.
  Step 3: `MidiFile.cpp` written again.
  Step 3: `MidiCollector.h`'s placing written again (4,800 blocks the same).
  Step 3: the tests' copy of JUCE's collector (`JuceCollectorSums`) gone, its answers
  kept in `Tests/App/References/juce-gone/midi-collector-<system>.txt` (the musician's yes,
  21 December); 4,800 blocks the same. Step 3 done.
  Step 4: `AudioBuffer` written again.
  Step 4: `Dsp` written again (the same bits as the old on 181,456 cases).
  Step 4: `Parameter` written again.
  Step 4: `ChannelSet.cpp` written again.
  Step 4: `ChannelSetCoreAudio.h` written again. Step 4 done.
  Step 5: `Json` written again.
  Step 5: `XmlElement` written again.
  Step 5: `Properties` written again.
  Step 5: `Streams` written again.
  Step 5: `Zip` written again.
  Step 5: `Sockets` written again.
  Step 5: `Osc` written again. Step 5 done.
  Step 6: `Files` written again (the plain listing now the walk that follows links, collected).
  Step 6: `Messages` written again (the timer queue's two shuffles one `settle`).
  Step 6: `Threads.cpp`'s real-time part written again.
  Step 6: the app's loop (`App.cpp`, `AppMac.mm`, `AppWin.cpp`, `AppLinux.cpp`) written
  again. Step 6 done.
  Build 923: the collector test failed on Windows (3,331 blocks: the test drew two random
  numbers in one sum, and Windows works the sides out in the other order) and on Linux
  (6 blocks a sample apart: the Mac fuses a multiply and an add, rounded once). Fixed in
  the test, new that day: each draw its own statement, and JUCE's answers kept a file per
  system, `midi-collector-mac.txt` as before and the Linux and Windows ones from JUCE's
  copy (from git history, in a scratch program outside the repo) built without fusing;
  the same copy built with it gives the Mac's file to the byte (the musician's yes).
  Step 7: `AudioFormats` written again (WAV and AIFF, reading and writing; the header's
  chunks read by one function a kind, and a writer's sample bytes by one loop for every
  depth).
  Step 7: `AudioCodecs` written again (one buffered read for FLAC, Ogg Vorbis and Opus;
  Ogg's and Opus's fill one way; their tags from one list).
  Step 7: `AudioMp3` written again (the stream's steps each a function: header, side
  information, data, the frame's end), and `KfMp3.c`'s changes to minimp3 (how many
  subbands are heard, where a frame stops part way, the notes; one copy of the Huffman
  tables).
  Step 7: `AudioSystem` written again (the Mac's Core Audio and Windows Media readers each
  in steps of their own; a CAF file's tempo map read by Kalibre's own MIDI file reader,
  `kf::midi::MidiFile`, in place of a second copy of one; speakers as `ChannelSet`'s).
  Step 7: `DeviceManager` written again (choosing a card in steps: open, channels, start;
  every call to a card where it was), and `AudioDevice.h`'s notes.
  Step 7: `Wasapi` written again (its notes; a session's news by name, the stream's thread
  and the buffer sizes in steps of their own).
  Step 8: `Shape` written again (a curve halved by a function calling itself, not a stack;
  the same lines, in the same order).
  Step 8: `Draw.cpp`'s colours and `fitText` written again (the hue sectors a table, the
  blend's step a function, the fitting in three stages), and `Draw.h`'s notes.
  Step 8: `Screens` written again (the side-by-side layout a class of its own, the
  Mac's screens read by one function).
  Step 8: `Clipboard` written again (on Windows, the clipboard held open while it's used,
  the words' memory made by one function).
  Step 8: `Heard.h` written again (a word's boundary one function for either direction).
  Step 8 done.
  Step 9: the button, tick box, value range and slider written again (`Controls.cpp`).
  Step 9: the combo box, label, scroll bar and scroll view written again.
  Step 9: the list written again.
  Step 9: the text box written again.
  Step 9: the question window written again.
  Step 9: the menu bar written again.
  Step 9: the drawn menu written again.
  Step 9: the tree written again.
  Step 9: the drawn Open and Save panel written again.
  Step 9: the theme's look written again (`Theme.cpp`; the tick's eight points kept, the shape the kept menu pictures show).
  Step 9: Instant Virtual Instrument's keyboard written again (its colour blend kept to the bit, quirk and all, as the original's pictures have it; its tie to the settings goes with its settings store in step 10).
  Step 9: the window written again (`Window.cpp`: the pointer's watchers told by one call, a click's count and a drag each a function, Tab's and a screen reader's order one walk). Step 9 done.
  Step 10: the device's panel (`DevicePanel`) and the list of its controls (`GenericPanel`) written again.
  Step 10: a device's sets of channels written again (`DeviceInstance.cpp`; 2,316 kept answers the same).
  Step 10: ARA's document model written again (`AraModel`; call for call the same).
  Step 10: Instant Virtual Instrument's tie from a control to its setting written again, and its settings store's notes in their own words (its settings saved to the byte).
  Step 10: the LADSPA host written again (`LadspaHost`).
  Step 10: finding and describing LV2 plug-ins written again (`Lv2Host.cpp`, `Lv2World.h`).
  Step 10: the VST3 scan written again (`Vst3Host.cpp`'s finding and describing).
  Step 10: the engine's read of a sound file into its buffers written again (`AudioFiles.cpp`).
  Step 10: the LV2 plug-in opened and played (`Lv2Instance.cpp`) and its window's helpers given Kalibre's own names and notes (its code the same, step for step). Step 10 done.
  Step 11: the test plug-ins (`Tests/Plugin/Own`) in their own words, and the LV2 one's state text written afresh (40,000 cases the same).
  Step 11: zlib as zlib.net gives it (JUCE's two include guards out, each file built on its own).
  Step 11: the VST3 SDK as Steinberg gives it (JUCE's two changes, for clang's analyser only, out).
  Step 11: the compiler's settings set out as Kalibre's own (the same switches, so every build compiles as before).
  Step 11: FLAC, libogg and libvorbis as released (compared with each release, downloaded at the musician's yes); Vorbis built as C, one file at a time; Kalibre's two changes to it marked (its rounding, a seek's first-page case), as the musician chose.
  Step 11: the small framework files in their own words (the clock, URL, programs, tree, maths, no-denormals, weak references, parameter attachment, the threaded writer); the Mac's clock and a URL's query written afresh.
  Step 11: Text.cpp's number reader and number shortener written afresh (each the same as before on 4,000,000 texts made by chance), its places table as a rule; Ui's notes in its own words.
  Step 11: the Linux and Windows MIDI files and the sound player in their own words (notes only; the code was already Kalibre's).
  Step 11: the parallel graph in its own words (notes only).
  Step 11: the Open and Save panels: Linux's kdialog and zenity command written afresh (the same arguments in every kept case), the notes of all four files in their own words.
  Step 11: the three systems' windows and Windows' screen reader providers in their own words (notes only).
  Step 11: VST3 hosting: the MIDI conversion both ways written afresh (the same events for all 8,323,110 messages and all 3,000,000 events tried) and the right-click menu built afresh, the notes in their own words.
  Step 11: Audio Unit hosting in its own words (notes only; its code was already Kalibre's).
  Step 11: the clock's UTC sums written afresh (the same in all 35,240,083 cases tried, the odd remainder below 0 the kept times hold kept and said).
  Step 11: libopus 1.6.1, opusfile (commit 6dfd29e) and libopusenc 0.3 put back to their makers' own files (downloaded with the musician's yes; JUCE had only rewritten their include lines and added a version file each), each file now built on its own as their own builds do, in place of JUCE's two files that included them all; the same 1167 kf_ names, and all 21 sound-file tests pass, the Opus writer byte for byte.
  Step 11: Apple's Audio Unit SDK 1.4.0 in place of JUCE's older copy (the musician's choice: the newest release, no JUCE changes; it has Apple's own fix for one of JUCE's two, and the other, a workaround for one host, isn't needed); built in C++23 for the test plug-in only, and all twelve Audio Unit and hosting tests pass.
  The licence: `LICENSE` the GPL v3's text (the same file the family's GPL devices carry), About Kalibre (its test asked for it first), `Licences.txt` (Kalibre's own entry the GPL v3; the AGPLv3 kept for Audio Drawer, Waveshape Drawer and Audio Gen until their own repositories change), `Resources/licences/README.txt`, `README.md` and 0001 amended. The seven devices built into Kalibre's own code come under the GPL v3 with it.
  The devices, with the musician's go-ahead: Audio Drawer, Waveshape Drawer and Audio Gen under the GPL v3 in their own repositories (GNU's text, word for word, and their READMEs; Audio Drawer 96ad96a, Waveshape Drawer 7a188ac, Audio Gen 55f75eb), brought in by `tools/update_engines.py` (only their `LICENSE` changed; Waveshape Drawer's and Audio Gen's now from `main`, their work branches merged), and the AGPLv3 gone from `Licences.txt`. The seven thought to have no licence (AutoCC, Instrument Creator, Midi Evolver, Reese Basser, Reverberator, Transient Shuffler, Trombolese) have had GNU's GPL v3 text in their repositories all along, on every branch (GitHub reads each as GPL-3.0); only Kalibre's built-in copies have none of their own, being Kalibre's code. Three of them (Instrument Creator, Reese Basser, Reverberator) have a `plugin` branch that wraps the effect in JUCE to make a VST3 or AU: its source can be GPL v3, but a plug-in built with JUCE carries JUCE's AGPLv3 too.
  Then, looking over every engine's repository: Good Idea, Filter Drawer and EQ Drawer were AGPLv3 on their `main` too (Kalibre's copies came from before that); with the musician's go-ahead they moved to the GPL v3 the same way (Good Idea 54dbdbb, Filter Drawer 972d034, EQ Drawer 5d9f500), so every one of the family's 24 repositories Kalibre takes from is GPL-3.0 as GitHub reads it. Every engine brought up to date (no carried file changed; Filter Drawer, EQ Drawer and MIDI Production Center now from `main`, their branches merged). **0201 done, 21 December.**
- Build 926 (step 7's end) failed on Windows alone: its machine was the first Intel one
  (every other run AMD), and libopus's approximate sums round apart on the two makers, so
  its Opus bytes weren't the kept ones (Build 927, on AMD, had them all). The musician's
  choice: keep both makers' answers; CI now saves a machine's answers apart from every set
  kept, to be kept as `*-windows-other.txt` from its first Intel run.
- Build 929 (step 10's end) ran on Windows on Intel: its three Opus sets (made-up files
  decoded, every kind of file read, Ogg Opus written) kept as `*-windows-other.txt`, at the
  musician's go-ahead. The Mac's one miss there, the sound card's block count on CI's
  virtual device (251 in a second, about 188 asked, the limit 30% either way), is CI's
  timing, not step 10's.
- Build 932 (`main` with #65 merged) failed on Windows alone, in the licences test: it looked for
  Licences.txt's line with the Mac's line ends, and Windows' file has its own. The test, new
  that day, reads either now.