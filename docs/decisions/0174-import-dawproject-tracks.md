# 0174. Import DAWproject Tracks: another program's song added to the open one

## Context

Asked (9 December): Kalibre could only open a DAWproject as a new song
(0077); it should also add a DAWproject's tracks to the song that's open.

## Decision

- **File > Import DAWproject Tracks…**, under Open a DAWproject…. The file is
  read exactly as Open reads it (`Controller::readDawProject`, shared by
  both): its audio out of the zip into "<name> Audio" beside it (as 32-bit
  float WAV, 0079), its plug-ins matched to this computer's by name,
  Kalibre's own devices' states from the file.
- **Its tracks, folders and returns** come in after this song's tracks
  (`presets::insert`, as a track preset's do, 0162), numbered afresh: every
  clip, note, device and automation lane; sends, outputs, sidechains and
  folders follow their own tracks; its articulation maps come too unless
  the song has one of the same name. Alias clips (0037) stay linked among
  themselves, never to this song's; takes are numbered afresh too.
- **Its returns are its own**, even one named as one of this song's (a
  track preset reuses the song's by name; an imported song's "Hall" may be
  nothing like this one's): `insert`'s `reuseReturns` false.
- **Folders join the song's of the same name** (asked after): an imported
  folder named as one the song has where it would go (any case; at the
  top, or inside a folder it already joined) isn't added; its tracks go at
  the end of the song's folder instead, and the folders inside it join
  the same way, so importing several songs fills one Strings folder
  (`presets::insert`'s `mergeFolders`). A new folder inside a joined one
  is made there, with its tracks. The imported folder's own plug-ins and
  settings aren't brought: the song's folder is the bus. The message line
  says how many joined. Track presets still bring their own folders.
- **This song stays itself**: its tempo, time signatures, key, markers,
  sections and master; the imported master's plug-ins aren't brought.
  Clips land on the same bars and beats; when the tempos differ the
  message line says so, as audio that isn't warped may not line up.
- **One undo step**; what came in is chosen; the message line says how
  many tracks, which plug-ins this computer hasn't, and what wasn't carried.

## Consequences

Tested (`TestTrackKinds.cpp`): a song with a return, audio and a synth
exported, then imported into a song at another tempo with a return of the
same name: tracks added after its own, ids all unique, the send to the
imported return, the clip on its beat, the tempo kept and the difference
said, one undo step that takes it all back. Open a DAWproject… unchanged.
Folders (`TestTrackPresets.cpp`, `TestTrackKinds.cpp`): two imports' Strings
fill the song's one Strings, nested Divisi joins Divisi, a new Solo folder
is made inside Strings, Brass made once and filled again.
