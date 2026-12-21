# What Kalibre Player needs from Kalibre's own framework

Written 21 December 2026, at the end of stage 6 (JUCE gone, 0199), from
Kalibre Player's `main` (KallumS/Kalibre-Music-Player, version 0.3.3, last
pushed 29 November). Nothing in the player was changed: this is the list of
what it would take, for when the musician wants the player off JUCE too.

**Where the player stands:** it still fetches JUCE (`cmake/App.cmake`,
the same version Kalibre had) and builds with `juce_add_gui_app`. 63 of
its 94 source files use JUCE, all in `Source/App` and `Source/Engine`; its
`Source/Core` has none, as Kalibre's. It links `juce_audio_utils`,
`juce_audio_processors` (hosting VST3 and AU), `juce_dsp` and
`juce_gui_extra`, and FFmpeg, TagLib and libarchive of its own.

The four pieces of layer 7 the player was named for, and what each gives it:

## Piece 1: the libraries JUCE carried, kept in Kalibre's `ThirdParty/`

- `vst3sdk` and `AudioUnitSDK`: the player hosts VST3 and AU plug-ins
  (`JUCE_PLUGINHOST_VST3=1`, `_AU=1`). Kalibre hosts AU with Apple's own
  headers alone; the SDK copy is for its test plug-in only.
- `codecs/flac`, `codecs/ogg`, `codecs/vorbis`: the player sets
  `JUCE_USE_FLAC=1` and `JUCE_USE_OGGVORBIS=1` (its converter's FLAC and
  Ogg writing; FFmpeg reads). Opus too if it ever writes Opus.
- `zlib`: pictures (`juce::Image`, `ImageFileFormat`: album art) through
  Kalibre's own PNG.
- With them, `cmake/Licences.cmake`'s way of gathering every licence into
  Licences.txt.

## Piece 2: the system macros and Kalibre's own app bundle

- `KF_MAC`, `KF_WINDOWS`, `KF_LINUX` (`Source/Framework/BuiltFor.h`) in
  place of `JUCE_MAC` and the rest.
- Kalibre's own CMake app (`kalibre_program` in Kalibre's
  `cmake/App.cmake`: the bundle, Info.plist, icon, version) in place of
  `juce_add_gui_app`; the player needs its `DOCUMENT_EXTENSIONS` (mp3 to
  pls, 23 kinds) written into the Info.plist's document types, which
  Kalibre's doesn't do yet; and the console programs (`KPAppTests`,
  `KPRender`) as Kalibre's test program and KalibreRender are built.

## Piece 5: the sound side

- The sound card: `AudioDeviceManager`, `AudioIODevice`,
  `AudioIODeviceCallback` (with its context) → Kalibre's own device
  manager and its callback (`docs/framework/device-manager.md`), and its
  Audio tab if the player's settings show one.
- Plug-ins: `AudioPluginFormatManager`, `KnownPluginList`,
  `PluginDescription`, `AudioPluginInstance`, `AudioProcessorEditor` →
  Kalibre's own hosting (`Vst3Host`, `AuHost`, `DeviceInstance`), its
  plug-in list and scan (`PluginManager`, in Kalibre's engine, not yet
  in the framework: it would have to move into `kf`, or be copied), and a
  plug-in's window (`kal::PluginWindow`, `DevicePanel`).
- The visualisers' `juce::dsp::FFT` → `kf::dsp::FFT` (the same results);
  `juce::dsp::WindowingFunction` has no Kalibre counterpart yet (a few
  lines to add to `kf::dsp`, proved against JUCE's kept answers).
- Kalibre's own buffers, MIDI types and resampler where the player's
  engine uses JUCE's.

## Piece 7: the application, its message loop and the menu bar

- `JUCEApplication`, `START_JUCE_APPLICATION` → `kf::app`
  (`docs/framework/app.md`): start-up, quitting, files opened from the
  Finder (the player's document types), one copy running.
- `MessageManager` and `Timer` → `kf::messages` and Kalibre's timers.
- `MenuBarModel`, `MenuBarComponent`, `ApplicationCommandManager`,
  `CommandID`, `ApplicationCommandInfo` → Kalibre's menus (the Mac's own
  menu bar; `kf::ui::MenuBar`, drawn, on Windows and Linux) and its own
  commands.
- `DocumentWindow` → `kf::ui::Window`.

## Beyond those four pieces

The player's views need the rest of layer 7's piece 6 as well, which the
request didn't name: `Component` and `Graphics` (Kalibre's `kf::ui::View`
and `kf::draw::Canvas`), its look (`LookAndFeel`, 45 uses: Kalibre's theme
look), `PopupMenu`, `ListBox` and `TableListBox`, `Slider`, `TextEditor`,
`ComboBox`, `Label`, `TextButton`, `ToggleButton`, `TabbedButtonBar`
(Kalibre's `Controls.h` and the drawn menus), `AlertWindow` (Kalibre's
questions), `TooltipWindow` (tips), `FileChooser` (Kalibre's file panels),
`FileDragAndDropTarget` (drag and drop); and layer 6's: `String`, `File`,
`XmlElement`, `var`, `PropertiesFile`, `MemoryBlock`, streams (all
Kalibre's own now), and `URL` (MusicBrainz: Kalibre's own network,
`docs/framework/url.md`; on Linux the player loads libcurl for it).
Its media keys (`MediaKeysMac.mm`, `MediaKeysWin.cpp`) are its own already.

In short: almost everything the player uses has a Kalibre counterpart now,
proved against JUCE's; what doesn't is the Info.plist's document types, a
windowing function, and the plug-in list living in Kalibre's engine rather
than in `kf`. The work would be a stage of its own in the player's repo.
