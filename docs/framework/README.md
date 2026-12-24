# Kalibre's framework (`kf`)

Kalibre's own framework replaced JUCE one part at a time
([the plan](../research/OWN-FRAMEWORK.md), decision 0191); JUCE has been
gone since 20 December 2026 (stage 6, 0199 layer 7, piece 9). This folder is
its manual. It is written for whoever has to find out why something broke:
a later session, another developer, or the musician reading over their
shoulder. So each part is explained in plain words first, with the detail
after.

**The rule: no framework code without its page.** A part of `kf` is merged
only with its page here, written from [the template](TEMPLATE.md), and a
change to how a part behaves changes its page in the same pull request.
A page that's wrong is a bug.

## What it is for

The musician's own words (11 December 2026): *"optimised for large projects
containing hundreds of tracks and for projects with heavy automation and
modulation. The UI should feel as snappy and responsive as possible, with
rock solid stability."* And (11 December, later): *"every feature currently
in Kalibre runs at least the same or better than in JUCE."* Every part is
judged against those five, and each has measures in the
[benchmark](benchmark.md):

| Aim | What it means for the code | Measured by |
| --- | --- | --- |
| **Nothing lost, nothing worse** | Every feature Kalibre had with JUCE works with Kalibre's own parts, at least as well: the same results (the same sound, bit for bit, where it should be), the same or better speed and memory, on all three systems. A part's page lists every feature it touches and how each is checked. Kalibre's own way stayed behind its switch, with JUCE's the default, until it passed all of them; JUCE's ways were taken out after the musician's UAT of 16 December with Kalibre's the default (0199 layer 7, no release between), and JUCE itself on 20 December. | The app tests and cancellation tests, held to JUCE's answers kept in `Tests/App/References/`; KalibreBench; the part's parity list |
| **Hundreds of tracks** | Work grows with what changed, not with the song: one track edited costs the same in a 10-track and a 1,000-track song. Nothing on the audio thread loops over every track that isn't playing. | `audio.*tracks.*`, `change.addTrack`, `song.*` |
| **Heavy automation and modulation** | Automation and modulators worked out once per block per control, cheaply and without allocating, smooth between points; a lane of 10,000 points costs no more to play than one of 10. | `automated.*` |
| **A snappy window** | Every gesture answered in one frame (16 ms at 60 Hz): only what changed is drawn again, nothing slow on the message thread, and nothing the window does ever waits for the audio thread or a plug-in. | `window.*`, `response.edit` |
| **Rock-solid stability** | Nothing a plug-in does takes Kalibre down (stage 1); every part has tests that fail first; every failure says where and why, in words, and leaves a crash report naming the part. | crash reports, the tests, `docs/framework/TROUBLESHOOTING.md` |

## The parts

| Part | Page | Code | Status |
| --- | --- | --- | --- |
| Which system it's built for (stage 6) | [built-for.md](built-for.md) | `Source/Framework/BuiltFor.h` | Kalibre's own, no JUCE (0199, layer 7): `KF_MAC`, `KF_WINDOWS`, `KF_LINUX`, `KF_DEBUG`, JUCE's answers |
| How the app is made (stage 6) | [app-build.md](app-build.md) | `cmake/App.cmake`, `Resources/Info.plist.in`, `Resources/Kalibre.rc.in` | Kalibre's own (0199, layer 7): the bundle, Info.plist, icon and Windows' resources as JUCE's app maker made them |
| Folders: where Kalibre keeps its files | [folders.md](folders.md) | `Source/Framework/Folders.*` | Kalibre's own, no JUCE: on Kalibre's own `kf::File` since 0199 layer 7, piece 6 (JUCE's `File` built the path before) |
| The benchmark | [benchmark.md](benchmark.md) | `tools/Bench.cpp` | Runs on CI for every build (0191) |
| Plug-ins apart (stage 1) | [plugins-apart.md](plugins-apart.md) | `Source/Engine/PluginApart.*` | Designed (0192); layers 1 to 7 done (ARA apart, layer 7, 12 December); off unless `KALIBRE_PLUGINS_APART=all` |
| Kalibre's own VST3 and AU hosting | [vst3-host.md](vst3-host.md) | `Source/Engine/Vst3Host.*`, `AuHost.*` | Built and tested against JUCE's (0192, layer 6); used by default (0199, layer 4), the only one since layer 7 |
| The test plug-ins (stage 6) | [test-plugins.md](test-plugins.md) | `Tests/Plugin/Own/` | Kalibre's own, no JUCE (0199, layer 7, piece 4): the test VST3, AU, LV2 and ARA VST3 on the formats' own interfaces, every line a host sees and every sample JUCE's made ones'; the hosting tests use them |
| Kalibre's own LADSPA hosting (Linux) | [ladspa-host.md](ladspa-host.md) | `Source/Engine/LadspaHost.*`, `LadspaAbi.h` | Kalibre's own by default (0199 layer 4), every answer and sample JUCE's; the only one since layer 7 |
| Kalibre's own LV2 hosting (Linux) | [lv2-host.md](lv2-host.md) | `Source/Engine/Lv2Host.*` | Done (0199 layer 4): its scan, opening, playing and window Kalibre's own by default, JUCE's to the field, the sample and the pixel (Linux's window tried by CI) |
| The channel between processes | [apart-channel.md](apart-channel.md) | `Source/Framework/Apart.*` | Kalibre's own, no JUCE; tested; used by plug-ins apart |
| The Mac's sound cards (stage 2) | [coreaudio.md](coreaudio.md) | `Source/Framework/CoreAudio.*`, `Source/Engine/OwnAudioDevice.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| Linux's sound cards (stage 2) | [alsa.md](alsa.md) | `Source/Framework/Alsa.*`, `Source/Engine/OwnAudioDevice.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| Windows' sound devices (stage 2) | [wasapi.md](wasapi.md) | `Source/Framework/Wasapi.*`, `Source/Engine/OwnAudioDevice.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| Windows' MIDI ports (stage 2) | [winmidi.md](winmidi.md) | `Source/Framework/WinMidi.*`, `Source/Framework/MidiTimed.h`, `Source/Engine/OwnMidi.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| Linux's MIDI ports (stage 2) | [alsamidi.md](alsamidi.md) | `Source/Framework/AlsaMidi.*`, `Source/Framework/MidiTimed.h`, `Source/Engine/OwnMidi.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| JACK (stage 2) | [jack.md](jack.md) | `Source/Framework/Jack.*`, `Source/Engine/OwnAudioDevice.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| The Mac's MIDI ports (stage 2) | [coremidi.md](coremidi.md) | `Source/Framework/CoreMidi.*`, `Source/Engine/OwnMidi.*` | Kalibre's own, no JUCE (0193, layer 6); the only one (0199 layer 7, piece 5b), JUCE's gone |
| Room for a block's MIDI (stage 2) | [events.md](events.md) | `Source/Framework/Events.*` | Kalibre's own, no JUCE (0193, layer 5); in use: every node's MIDI room |
| A device's knobs, switches and choices (stage 6) | [parameter.md](parameter.md) | `Source/Framework/Parameter.h` | Kalibre's own, no JUCE (0199, layer 3); nothing in the app shows them to JUCE since 0199 layer 7, piece 5c |
| A panel's knob tied to a device's control (stage 6) | [parameter-attachment.md](parameter-attachment.md) | `Source/Framework/ParameterAttachment.*` | Kalibre's own, no JUCE (0199, layer 7, piece 5c); JUCE's `ParameterAttachment`; every built-in device's panel uses it |
| Plug-in descriptions, the plug-in list and hosted plug-ins (stage 6) | [plugins.md](plugins.md) | `Source/Framework/PluginDescription.*`, `PluginList.*`, `Plugin.*`, `NativeChild.h`, `NativeChildMac.mm`, `NativeChildWin.cpp`, `NativeChildLinux.cpp` (the system's own view a plug-in's window goes in, on each system) | in use (0199, layer 4): JUCE's to the letter; the plug-in manager keeps its list in it and finds VST3s and Audio Units with Kalibre's own scans; Kalibre's own hosting makes each VST3 and AU one of Kalibre's own processors (`Plugin`), and CLAP; a plug-in's window a view the system embeds (`PluginView` in a `kf::ui::NativeChild`), held straight in Kalibre's window |
| Crossover filter and FFT (stage 6) | [dsp.md](dsp.md) | `Source/Framework/Resampler.*`, `Source/Framework/Dsp.*` | Kalibre's own, no JUCE (0199, layer 3): JUCE's samples to the last bit; the Multiband, Container and Stereo Split use them |
| Decibels and smoothed levels (stage 6) | [gain.md](gain.md) | `Source/Framework/Gain.h` | Kalibre's own, no JUCE (0199, layer 3); the fader, sends and metronome use them |
| Something that plays sound (stage 6) | [processor.md](processor.md) | `Source/Framework/Processor.h`, `Source/Engine/DeviceInstance.h` | Kalibre's own, no JUCE (0199, layer 3); in use: the fader, sends, metronome, the FX track's gate and blend, a switched-off plug-in's delay, the JSFX devices, Note Splitter, Kalibre Drums, Drum Pads, the Clip Launcher, the built-in instruments, the Multiband, the Stereo Split, the Container, XY Morph, the Hardware Insert, the family's ReaImGui and gfx tools and every track's source, and every hosted plug-in, held by Kalibre's own graph (0199 layer 7, piece 5c) |
| A block of sound (stage 6) | [audio-buffer.md](audio-buffer.md) | `Source/Framework/AudioBuffer.*` | Kalibre's own, no JUCE (0199, layer 3): JUCE's `AudioBuffer` bit for bit (vDSP on the Mac, as JUCE's); every device in the graph plays on it (0199 layer 7, piece 5c) |
| A MIDI message (stage 6) | [midi-message.md](midi-message.md) | `Source/Framework/MidiMessage.*` | Kalibre's own, no JUCE (0199, layer 7, piece 5a): JUCE's `MidiMessage` byte for byte; note names, MIDI files, Kalibre's VST3 and CLAP hosting and the built-in devices use it, and the MIDI inputs and every block's MIDI since pieces 5b and 5c |
| MIDI files and sequences (stage 6) | [midi-file.md](midi-file.md) | `Source/Framework/MidiFile.*` | Kalibre's own, no JUCE (0199, layer 7, piece 5a): JUCE's `MidiFile` and `MidiMessageSequence` byte for byte; import, export, the preview and the scan use them |
| The device manager, the cards' shape and Bluetooth MIDI pairing (stage 6) | [device-manager.md](device-manager.md) | `Source/Framework/DeviceManager.*`, `AudioDevice.h`, `BluetoothMidi.*`, `BluetoothMidiMac.mm` (the Mac's pairing window, CoreAudioKit's own) | Kalibre's own, the only one (0199, layer 7, piece 5b): JUCE's `AudioDeviceManager` rule for rule on made-up cards; the engine and the Audio tab (`Source/App/AudioSetup.*`, compared with JUCE's chooser) on it |
| The envelope and the no-denormals switch (stage 6) | [envelope.md](envelope.md) | `Source/Framework/Envelope.h`, `Denormals.h` | Kalibre's own, no JUCE (0199, layer 7, piece 5a): JUCE's `ADSR` bit for bit and `ScopedNoDenormals`; the built-in instruments and the engine use them |
| A block's MIDI (stage 6) | [midi-buffer.md](midi-buffer.md) | `Source/Framework/MidiBuffer.*` | Kalibre's own, no JUCE (0199, layer 3): JUCE's `MidiBuffer` byte for byte; the graph's nodes are handed it |
| Which speakers a plug-in's channels are for (stage 6) | [channel-set.md](channel-set.md) | `Source/Framework/ChannelSet.*`, `ChannelSetCoreAudio.h` | Kalibre's own, no JUCE (0199, layer 7): JUCE's `AudioChannelSet` and its Mac layouts, answer for answer; the AU and VST3 hosts use it |
| Live MIDI for the next block, and the player (stage 6) | [midi-collector.md](midi-collector.md) | `Source/Framework/MidiCollector.h`, `Source/Engine/OwnPlayer.h` | Kalibre's own, no JUCE in the collector (0199, layer 3); the player with Kalibre's own graph |
| The small sums: largest, limit, rounding, pi, random numbers (stage 6) | [maths.md](maths.md) | `Source/Framework/Maths.h` | Kalibre's own, no JUCE (0199, layer 6); used throughout, JUCE's answers to the bit |
| The clock and the date (stage 6) | [clock.md](clock.md) | `Source/Framework/Clock.h` | Kalibre's own, no JUCE (0199, layer 6); the clocks JUCE reads, its words for dates |
| The computer's details: system, processor, counts, environment (stage 6) | [system.md](system.md) | `Source/Framework/System.h` | Kalibre's own, no JUCE (0199, layer 6); JUCE's words |
| Locks and the lock-free queue (stage 6) | [locks.md](locks.md) | `Source/Framework/Locks.h` | Kalibre's own, no JUCE (0199, layer 6); made as JUCE's |
| Byte streams, in memory and in files (stage 6) | [streams.md](streams.md) | `Source/Framework/Streams.*` | Kalibre's own, no JUCE (0199, layer 6); JUCE's bytes; plug-ins apart, ARA, the MP3 writer and zips use it |
| Zips and squeezing (stage 6) | [zip.md](zip.md) | `Source/Framework/Zip.*`, `ThirdParty/zlib` | Kalibre's own (0199, layer 6), on Kalibre's own copy of JUCE's zlib; JUCE's bytes; File > Archive, DAWproject, `.mxl` and Falcon patches use it |
| Network sockets: TCP and datagrams (stage 6) | [sockets.md](sockets.md) | `Source/Framework/Sockets.*` | Kalibre's own, no JUCE (0199, layer 6); talks to JUCE's both ways on this computer; the MCP server, OSC and network MIDI use it |
| Open Sound Control (stage 6) | [osc.md](osc.md) | `Source/Framework/Osc.*` | Kalibre's own, no JUCE (0199, layer 6); JUCE's bytes and matching; the control surfaces' OSC uses it |
| Other programs, libraries and opening files (stage 6) | [programs.md](programs.md) | `Source/Framework/Programs.*` | Kalibre's own, no JUCE (0199, layer 6); JUCE's `ChildProcess` and `DynamicLibrary`; CLAP, LADSPA, LV2's windows and DAW Battle Pass use it |
| Web addresses (stage 6) | [url.md](url.md) | `Source/Framework/Url.*` | Kalibre's own, no JUCE (0199, layer 6); JUCE's `URL` as far as Kalibre uses it, no downloading; the MCP server, Help > Kalibre on GitHub, Final Cut XML and the patch library use it |
| The settings file (stage 6) | [properties.md](properties.md) | `Source/Framework/Properties.*` | Kalibre's own, no JUCE (0199, layer 6); JUCE's `PropertiesFile` to the byte; `Kalibre.settings` uses it |
| A film in a view (stage 6) | [video.md](video.md) | `Source/Framework/Video.h`, `VideoMac.mm`, `VideoWin.cpp`, `VideoNone.cpp` | The Mac's own (AVFoundation, 0199 layer 6) and Windows' (Media Foundation, layer 7, run on CI's Windows since Build 902), each proved against JUCE's `VideoComponent`; Linux none, as JUCE |
| Pictures and PNG (stage 6) | [image.md](image.md) | `Source/Framework/Image.h`, `Image.cpp` | Kalibre's own, no JUCE (0199 layer 7, piece 6, step 7): the type and PNG on Kalibre's zlib, proved against JUCE's; the app's pictures on it (steps 7 to 9) |
| Text (stage 3) | [text.md](text.md) | `Source/Framework/Text.*` | Kalibre's own, no JUCE (0194, layer 2); proved against JUCE's `String`; the engine's text and the app's (0199, layer 6) |
| Files and folders (stage 3) | [files.md](files.md) | `Source/Framework/Files.*` | Kalibre's own, no JUCE (0194, layer 3); proved against JUCE's `File`; the engine's files and the app's, the library scan's walk among them (0199, layer 6) |
| Threads, timers and messages (stage 3) | [threads.md](threads.md) | `Source/Framework/Threads.*`, `Source/Framework/Messages.*`, `Source/Framework/Weak.h` (a pointer that becomes null when its object goes, as JUCE's `WeakReference`) | Kalibre's own, no JUCE (0194, layer 4); proved against JUCE's; every thread of Kalibre's since 0199 layer 6 (real-time threads, the thread pool, weak references too), and every timer, change message and async update |
| XML, JSON, base 64 and device state (stage 3) | [xml-json.md](xml-json.md) | `Source/Framework/XmlElement.*`, `Source/Framework/Json.*`, `Source/Framework/Tree.*`, `Source/Framework/Base64.*` | Kalibre's own, no JUCE (0194, layers 5 and 6); proved byte for byte against JUCE's `XmlElement`, `ValueTree`, `JSON`, `MemoryBlock` and `Base64`; every built-in device's state uses it |
| Lists that own what they hold (stage 6) | [containers.md](containers.md) | `Source/Framework/OwnedArray.h` | Kalibre's own (0199 layer 7, piece 6, step 11): JUCE's `OwnedArray` ported, proved step for step against it, the views' rows of controls on it |
| The application and its message loop (stage 6) | [app.md](app.md) | `Source/Framework/App.*`, `AppMac.mm`, `AppWin.cpp`, `AppLinux.cpp` | Kalibre's own (0199 layer 7, piece 7): the app's start, quitting, songs opened from the Finder, one Kalibre at a time, and kf's messages and timers on each system's own loop, in place of JUCE's application and MessageManager; proved against JUCE's loop |
| Audio files: WAV, AIFF, FLAC, Ogg, Opus, MP3, M4A and CAF (stage 4) | [audio-files.md](audio-files.md) | `Source/Framework/AudioFormats.*`, `AudioSource.h` (where a reader's bytes come from: a file, memory or a mapped file), `AudioCodecs.cpp`, `AudioMp3.cpp` (MP3 by Kalibre's own reader, where JUCE read with its own), `AudioWriting.*` (a writer fed from the audio thread, for recordings), `Mp3Encoder.*`, `Mp3EncoderTables.h` (Kalibre's own MP3 encoder, written after shine's, 0200), `codecs/`, `AudioSystem.cpp` | Kalibre's own, no JUCE (0195, layers 2 to 5); proved against JUCE's readers and writers, sample for sample and byte for byte; reads mapped files 2 to 3 times faster than JUCE's ordinary reader; FLAC, Ogg and Opus through its own copy of their decoders; MP3 through its own reader (minimp3) where JUCE used its own, a third faster; MP3, M4A and CAF through the Mac's and Windows' own; every sound Kalibre reads and writes goes through it (layer 6; JUCE's way back gone in 0199 layer 7), FLAC written by its own copy of libFLAC; MP3 export still shine's, Kalibre's own encoder (shine's bytes exactly) waiting for each system's answers to be kept (0200) |
| Drawing: the heavy views' canvas (stage 5) | [draw.md](draw.md) | `Source/Framework/Draw.*`, `Shape.*` (curves: JUCE's `Path` ported) | Kalibre's own, no JUCE (0196, layer 2; 0199 layer 7): every view draws through it, only what can be seen; each system's own drawing makes the pixels (Core Graphics, Direct2D, Cairo), or the graphics card; held to JUCE's pictures, kept (JUCE's `Graphics` made them until 0199 layer 7) |
| The graphics card: heavy frames drawn by Metal, Direct3D and OpenGL (stage 5) | [gpu.md](gpu.md) | `Source/Framework/Gpu.*`, `GpuView.*`, `GpuMetal.mm`, `GpuD3D11.cpp`, `GpuOpenGL.cpp` | On by default on all three (0196, layers 3 to 6), in Kalibre's own window (`kf::gpu::ViewDrawing`, 0199 layer 7, piece 8: Builds 905 to 909 had lost it with JUCE's carrier): Metal, Direct3D 11, OpenGL 3.3; each frame where it's drawn the quicker, measured; within the edges' smoothing of JUCE's pictures; the 100,000-note piano roll four to five times faster on screen, light frames as quick as JUCE's; `KALIBRE_SOFTWARE_DRAWING=on` for the software alone (the system's own drawing) |
| The window's own views, menus, controls, text and windows (stage 5b) | [ui.md](ui.md) | `Source/Framework/Ui.*`, `Source/Framework/Menu.*`, `Source/Framework/Question.*`, `Source/Framework/FilePanel.h`, `Source/Framework/Controls.*`, `Source/Framework/TextBox.*`, `Source/Framework/Window.*`, `Source/Framework/WindowMac.*`, `Source/Framework/DrawMac.*`, `Source/Framework/WindowWin.*`, `Source/Framework/DrawWin.*`, `Source/Framework/AccessWin.*`, `Source/Framework/Heard.h`, `Source/Framework/WindowLinux.*`, `Source/Framework/DrawLinux.*`, `Source/Framework/QuestionView.*`, `Source/Framework/Screens.*`, `ScreensMac.mm` (the screens: where each is, its usable area and scale), `Source/Framework/Clipboard.cpp`, `ClipboardMac.mm` (the system's clipboard; Linux's in `WindowLinux.cpp`), `Source/App/Uikf.*`, `Source/App/MenusMac.mm`, `Source/App/SettingsWindow.*`, `Source/App/PluginWindow.*`, `Source/App/MainWindow.*`; `tools/juce_uses.py --ui`, `tools/Bench.cpp` (`uiTimes`) | Done (0197, all seven layers), and no JUCE since 0199 layer 7: layer 1, counted and JUCE's measured (`ui.*`; a screen reader names 75 of the window's 77 controls, JUCE's 74); layer 2 done, Kalibre's own keys, mouse and views carried by JUCE's Component until Kalibre's own windows (a `DropCarrier` for those taking drops), the keys (every one as JUCE's, `Keys.json` byte for byte), every view Kalibre draws its own: the arrangement, the device rack (its panels hold a plug-in's own window as JUCE's part until stage 6), the devices' own windows and the Lua tools', the toolbox's box and the main window's frame (`MainView`) (JUCE's window side 662 uses, from 2,024); layer 3 done, every menu, question and file panel Kalibre's own (`kf::ui::Menu`, `kf::ui::Question`, `kf::ui::FilePanel`), menus shown by the Mac's own on the Mac (by default since 0199 layer 2, the only way since layer 7), Kalibre's drawn ones elsewhere (0199 layer 5); layer 4 done, every button, tick box, slider, knob, list, label, scroll bar and list Kalibre's own (`kf::ui::Button`, `kf::ui::TickBox`, `kf::ui::Slider`, `kf::ui::ComboBox`, `kf::ui::Label`, `kf::ui::ScrollBar`, `kf::ui::Viewport`, `kf::ui::ListBox`, drawn by the theme's `kf::ui::Look`, or a view's own, `View::setLook`, 0199 layer 4); layer 5 done, every box typed into Kalibre's own (`kf::ui::TextBox`, JUCE's `TextEditor` key for key and caret for caret; the system's typing and a screen reader through `kf::ui::TextInput`), a letter typed in 0.078 ms (JUCE's 0.102 ms); layer 6 done, `kf::ui::Window` carrying views itself and sending the mouse where JUCE does, event for event, and on the Mac `kf::ui::MacWindow` (an NSWindow drawn with the Mac's own drawing, `kf::draw::MacCanvas`, taking the Mac's mouse, keys and typing; the tip, drag and drop, VoiceOver), and every question asked in Kalibre's own question window (`kf::ui::QuestionView`, laid out as JUCE's `AlertWindow` to the pixel); on Windows `kf::ui::WindowsWindow` (Win32, drawn with Direct2D and DirectWrite) and on Linux `kf::ui::LinuxWindow` (X11, drawn with Cairo and Pango), each taking its system's mouse, keys, typing (and input methods), files dragged in, full screen and menus, and on Windows its screen reader (UI Automation, as JUCE's), what JUCE's windows had on all three; layer 7 done, the settings windows, DAW Battle Pass, every plug-in's own window, the main window with the browser and the toolbox Kalibre's own (`kal::SettingsWindow`, `kal::PluginWindow`, `kal::MainWindow`, a pop-up window, `kf::ui::Window::setPopup`; a plug-in's own view held by `kf::ui::Hosted`; JUCE's windows, `KALIBRE_JUCE_WINDOWS=on`, gone in 0199 layer 7, piece 6) |
| Things that move (after JUCE) | [motion.md](motion.md) | `Source/Framework/Motion.*` | Kalibre's own (0207): a number that goes to its place over a moment, for a view to draw from; the browser the first panel with it |
| Panels that say what they show | [declared.md](declared.md) | `Source/Framework/Declared.*`, `Source/App/Parts.*` | Kalibre's own (0209); the settings windows, then a panel at a time |
| Expression, note by note (after JUCE) | [note-expression.md](note-expression.md) | `Source/Framework/MidiPerNote.h` | Kalibre's own (0208): an MPE track's channels turned into notes with numbers of their own, for CLAP's and VST3's own note expression |
| Kalibre's drawn menus, Windows' and Linux's (stage 6), and the menu bar there (layer 7) | [drawn-menu.md](drawn-menu.md) | `Source/Framework/DrawnMenu.*`, `Source/Framework/MenuBar.*` | Kalibre's own, the only menus on Windows and Linux since 18 December (JUCE's `PopupMenu` and menu bar gone, 0199 layer 7); the Mac keeps the Mac's own |
| Kalibre's drawn Open and Save panel (Linux with neither kdialog nor zenity, layer 7) | [file-panel.md](file-panel.md) | `Source/Framework/FileBrowser.*` | Kalibre's own (0199 layer 7, piece 6, step 3), in place of JUCE's `FileBrowserComponent` and `FileChooserDialogBox` |
| A view's size limits and the resize corner (a device's window, layer 7) | [resizing.md](resizing.md) | `Source/Framework/Resizing.*` | Kalibre's own (0199 layer 7, piece 6, step 4): JUCE's `ComponentBoundsConstrainer` and `ResizableCornerComponent`, rule for rule |
| A list of rows in groups that open and close (a device's list of controls, layer 7) | [tree-view.md](tree-view.md) | `Source/Framework/TreeView.*` | Kalibre's own (0199 layer 7, piece 6, step 4b): JUCE's `TreeView` and `TreeViewItem`, rule for rule |
| The graph's shape (stage 2) | [graph.md](graph.md) | `Source/Framework/Graph.*` | Kalibre's own, no JUCE (0193, layer 1); in use by the parallel graph, which holds the nodes itself since 0199 layer 7, piece 5c (JUCE's graph before) |

As stages start, a row is added here for each part.

## Where to look when something breaks

[TROUBLESHOOTING.md](TROUBLESHOOTING.md) goes from what the musician sees
("the sound stopped", "the window froze", "Kalibre quit") to the part to
suspect and how to find out. Start there.

## How the code is laid out

- `Source/Framework/`: the framework, namespace `kf`. A part could use JUCE
  while it was half-way, until JUCE went (0199 layer 7); none does now. It
  never uses `Source/App` or `Source/Engine`: the framework is below them.
  Its parts build into the `KalibreFramework` library, which the core build
  has too, so their tests run with the core tests in seconds; the full
  build adds the codecs, zips and pictures to it (`cmake/App.cmake`), and
  `Folders.cpp` is built into `KalibreApp`.
- A part is one header saying what it does, in words, at the top (as
  `Folders.h` and `Apart.h` do), its `.cpp` files, its tests in
  `Tests/Framework/` (in `KalibreTests`) when they need no JUCE, and its
  page here.
- While a part replaced something of JUCE's, both stayed, behind a switch
  named on the part's page, until Kalibre's own had passed every test and
  measure on all three systems (the parity aim above). The page records
  the switch, its parity list, and when JUCE's way was taken out.

## Proving parity

For each part that replaced something of JUCE's:

1. **A parity list** on its page: every feature that goes through it (for
   plug-in hosting: loading, sound, MIDI in and out, parameters and their
   automation, states saved and restored, presets, windows, sidechains,
   multiple outputs, latency, ARA, scanning…), each with how it's checked
   (a test's name, a benchmark measure, or "by hand on the Mac", with what
   to do) and its state: not yet, both ways pass, Kalibre's own only.
2. **A phase cancellation test**, for every part that touches sound: the
   same thing rendered JUCE's way and Kalibre's, one turned upside down and
   added to the other at 64 bits (0081), must leave exact silence, not
   "nearly". First for the part alone, then for a whole song through the
   engine with heavy automation and modulation, with a control: the same
   render done twice JUCE's way must null too, so a song that can't (Kalibre
   Synth's Noise is seeded from the clock) is caught as the song's fault, not
   the framework's. The musician wants Noise kept random (11 December), so
   null tests leave it, and anything else meant to be random, out. Plug-ins apart's are in `Tests/App/TestApartPlugins.cpp`.
3. **Both ways on CI**, while JUCE was here: the app tests, the
   cancellation tests and KalibreBench ran once with JUCE's way and once
   with Kalibre's, in the same job on the same machine. Any test that
   passed one way and failed the other, or a measure worse by more than its
   noise, blocked the switch. Since JUCE went, CI holds Kalibre's to JUCE's
   kept answers instead (6).
4. **By hand**: what CI can't check (real plug-ins, the musician's
   libraries, their audio interface) goes on the session's "To try on the
   Mac" list, with Kalibre's way turned on by its switch while there was
   one.
5. **The switch flipped** to Kalibre's own by default only when 1 to 4
   were all green. JUCE's ways were removed after the musician's UAT of 16
   December rather than a release later, as first planned (0199 layer 7),
   with some by-hand rows still open on their pages.
6. **JUCE's answers kept** (0199 layer 7, piece 8), so a parity test still
   checks Kalibre's against JUCE's now JUCE is gone. The scene is run on
   both from one piece of code (a template on the type), each case's
   answers written as a line; JUCE's lines are kept in
   `Tests/App/References/<part>/` (a fingerprint a line when there are
   thousands, the words themselves when few), and Kalibre's are checked
   against them (`Tests/App/References.h`: `keepLines`, `differingLines`,
   `keepText`, `kept`). Recorded by running the test with
   `KALIBRE_RECORD_REFERENCES=1` on the Mac, and on each system by CI's
   Builds 910 to 915, the last with JUCE. Until JUCE's fetch went (piece 9)
   the test also checked the kept ones were still JUCE's answers
   (`KALIBRE_TESTS_ASK_JUCE`, gone with it). Each was proved twice:
   passing with JUCE not asked, and failing with Kalibre's side broken.
   An optimised build's answers are kept again for a macOS that changes
   them, measured against the old ones first (0226, `tools/mac_answers.py`).

## The words used

- **Message thread**: the thread that runs the window, menus and edits.
  It must never wait for long (that's a frozen window).
- **Audio thread**: the thread the sound card calls for each block. It must
  never allocate, lock or wait (that's a click or a dropout).
- **Block**: the sound worked out in one call, 64 to 2048 samples; at 64
  samples and 48 kHz, 1.33 ms. Every block must be done well inside that.
- **Helper process**: a separate program Kalibre starts (the plug-in
  scanner today, plug-ins themselves in stage 1), so its crash isn't
  Kalibre's.
- **Switch**: a setting, usually an environment variable, that picked JUCE's
  way or Kalibre's own for a part while both existed (none is left: JUCE
  is gone).
