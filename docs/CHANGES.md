# What changed, version by version

Kalibre is **1.1.22**. It has been numbered so since 1.0.0, on 24 December 2026, and each update raises the last
number, or the middle one when the musician says so (0234). **Kalibre > About Kalibre** (Help > About Kalibre on Windows and
Linux) says which you have, and its build: the number of the GitHub Actions run
that made it. Each change has its line here, under its version. The decision
records (`docs/decisions/`) say why.

Before that, Kalibre was numbered by build alone (0151, 30 November to 24
December: the headings that are dates), and before that by an **early** 1.0.0
to 1.9.0 (0136, 0145, 25 to 30 November), headed "Early" below. Those have
nothing to do with the versions since.

## 1.1.22 (1 January 2027)

*1.1.21 is on its own branch. There is no 1.1.16: it was this update's number until others went in first.*

- **A sustain pedal that isn't holding anything no longer changes AutoCC's curves** (0060, 0147), in the device and in the piano roll's **Auto**. Low pedal values restarted the fall again and again, and a pedal-up just before a note stopped it swelling.
- **AutoCC never leaves a CC stuck high** (0147) when you change **Mode**, **CC Out**, **MIDI In** or a lane's CC number, or clear a lane, while it plays. It's now its version 1.7.
- **AutoCC keeps MIDI channels apart** (0060, 0147): one channel's pedal or key-up no longer ends another's line, and each channel gets every lane's value with its first note. Auto does the same for a clip with notes on several channels.

## 1.1.20 (1 January 2027)

- **The Drawers' and Audio Gen's own keys work** (0251). Click in the window first. Tab and ⇧Tab move between controls, the arrows move the one you're on, ⌘Z undoes a stroke, ⌘= and ⌘- change the size of the words, and Delete and Esc do what they do in REAPER. The other devices made from REAPER scripts get these keys too, where they use them.
- **A ⌘ key a device uses itself no longer acts on the song too** (0251). With a Drawer in use, ⌘Z undoes its stroke and leaves the song alone, and ⌘D doesn't duplicate a clip. Keys it doesn't use, such as ⌘S, are still Kalibre's. Click outside the Drawer to undo in the song.

## 1.1.19 (31 December 2026)

- New: **Audio Visualizer** (Add > Kalibre > Audio Effects; 0250): twenty-five pictures that move with the music on the track, from an oscilloscope to fireworks, a tunnel and a city at night. The sound is unchanged. Choose one, or let it change every few bars.

## 1.1.18 (31 December 2026)

- **Exporting right after you put a damaged recording back works** (0246). For a moment, Kalibre could still say its sound was missing.

## 1.1.17 (31 December 2026)

- **Audio Drawer plays each note at its exact moment** (0153). Notes were pulled to the start of the audio buffer, and one shorter than the buffer could be silent.
- **Audio Drawer's sustain pedal holds only its own MIDI channel's notes** (0153), and so do All Notes Off and All Sound Off. It's now its version 1.3.1.
- **Filter Drawer changed from Natural to Linear while playing no longer sounds everything twice** (0154). Changing to or from Linear, or Linear's Quality, makes a short silence instead. It's now its version 1.4.1.
- **Waveshape Drawer says that Soft Clip Output can go a little over full level** (0154) with Oversampling on: up to about 0.6 dB, on loud and very high notes. Its sound is the same. It's now its version 1.4.1, and EQ Drawer 1.3.1.

## 1.1.15 (31 December 2026)

- **Transient Shuffler 1.4** (0066) has new controls. **Attack blend** mixes the borrowed attack with the sample's own, **Offset** and **Flip** line the two up by ear, and **Attack** and **Body** play one part of the result alone. The result's peak is shown beside it.
- **Its results are cleaner**: a peak inside the crossfade no longer turns the attack up too far, the body isn't shifted when that doesn't help, a short attack sample no longer leaves a silence, and a file too long to hold says so. A song that uses it may sound a little different at the splice.

## 1.1.14 (31 December 2026)

- **Orchestration Helper compares two instruments** (0068): type `flute vs oboe`, or click **Compare With…** on an instrument's page, for what the sources say about them together.
- **It keeps favourites and the pages you opened last** (0068), on its index. ⌘D (Ctrl+D) adds the page you're on. Both are the same in every song.
- **Its search reads the text before it guesses at typos** (0068): `mute` opened Flute, and `arco` Harp. It says where it found each match, and `Dvořák` can be typed with its accents.
- **Citations from sources not yet read in full say Pending** (0068). It's now version 1.4.

## 1.1.13 (31 December 2026)

- **Reverberator's materials always play at their own pitch** (0066). A Steel Handpan chosen after Cling Film or Leather came out about a semitone sharp. It's now its version 1.4.
- **Reverberator's Decay does what it says** (0066): Aluminium Foil rings longer when you turn it up, and PVC Pipe stays in tune. Below 100%, Aluminium Foil, Car Body Panel, Corrugated Tin Roof, Ice Sheet and Metal Barrel sound a little different in your songs, up to about 4 dB quieter at 50%.
- **Reverberator's knobs don't click when they move**, by hand or by automation (0066): Decay, Brightness, Pre-Delay, Drive, Low Cut and High Cut glide. Material, Size and Tuning still start the tail again.

## 1.1.12 (30 December 2026)

- **Midi Evolver never leaves notes stuck** (0066) when you change **MIDI In** or **Held Keys** while holding a chord. It's now its version 1.4.
- **Midi Evolver's bass no longer clashes** with inverted, augmented and diminished chords: it plays the fifth above its root only when you're holding it. A song with a Locked variation over such chords has a plainer bass than before.
- **Midi Evolver's own takes are never lost or mixed**: Record during a hold keeps that hold, and Undo after Clear brings the whole take back. To keep what it plays in Kalibre, still arm its track for MIDI and record.

## 1.1.11 (30 December 2026)

- **Random keeps its order in Starting Blocks and Starting Blocks Notation** (0068). It was dealt again with every change. The new **Shuffle** button deals another, and the order is saved with the song.
- **A block measured in Bars comes back in Bars** (0068) when the song is opened again. It came back in Repeats.
- **With its window open, a block follows the song's time signature** (0068) at the playhead. It waited until you changed a setting.
- **They say when something didn't work** (0068): a block that couldn't be put in the song, a MIDI file that couldn't be saved whole, and how many notes are too high or low for MIDI. They're now versions 2.10 and 1.7.

## 1.1.10 (30 December 2026)

- **A plug-in in a process of its own keeps a knob turned while nothing plays** (0192; plug-ins are only run so when asked, `KALIBRE_PLUGINS_APART`). A save before anything had played left it out, and it came back over Undo's settings or a program chosen after it.

## 1.1.9 (30 December 2026)

- **The Random Settings Report has Kalibre's own devices in it** (0104). It left them out.

## 1.1.8 (30 December 2026)

- **MIDI Production Center's short pad hits always sound** (0093). In Gate, one shorter than the audio buffer was silent.
- **MIDI Production Center never leaves notes stuck** when you hold a key past the end of sampling, or change a pad's note or play mode while its key is down. Its **Panic** also stops notes that only pass through it.
- **A duplicated MIDI Production Center keeps its own phrase**. Loading a clip into one replaced the other's.
- **Its pads play phrases of up to 8,192 notes in full**. They stopped at 4,096.

## 1.1.7 (29 December 2026)

- **Good Idea's Start at** (0093): Insert puts an idea at the playhead, or at the start of its bar.
- **Good Idea's Back and Forward bring back the whole idea**, its key, settings, swing and time signature too.
- **Good Idea's notes never run into the same note again**, a drum struck twice at once is one stroke, and short bars (3/16, 1/8) are the right length. The Random buttons use the same engine.
- **Good Idea says when a MIDI file couldn't be saved**, and leaves no half a file.

## 1.1.6 (29 December 2026)

- **Audio Gen plays a loop dropped on it about as loud as it was** (0156). Some came back far too loud, a high ping and a kick by up to 100 dB.
- **A file it hears nothing in leaves your loop alone** (0156). Silence, or a few clicks, wiped it.
- **Its MIDI notes play exactly when they should** (0156), not up to an audio buffer early.
- **Its 32 steps copy the first bar's notes** (0156), as well as its hits.
- **Its Insert Loop and Insert Sound follow its Volume** (0156): at the usual −10 dB, 10 dB quieter than before. What's already in your songs doesn't change.
- **Only its closed and open hats stop each other, in any lanes** (0156). Sounds heard into lanes 3 and 4 cut each other off.

## 1.1.5 (29 December 2026)

- **DAW Battle Pass can't lose your progress to a full disk or a damaged save** (0112). It keeps three backups, and says when it can't save.
- **Its weekly quests can be done whatever day you start** (0112): they fit what's left of the week.
- **Its bonus crate comes for a finished set you didn't claim** (0112).
- **Its "on 2 tracks" quests count tracks** (0112), not copies of a plug-in on one.
- **Notes you undo and redo don't count twice in it, and its day turns at 4am when the clocks change too** (0112).

## 1.1.4 (29 December 2026)

- **Instant Virtual Instrument keeps your sample when another can't be used**. A silent or too short one took its place in the saved song.
- **Its export never writes over a library already there**: another is numbered beside it, and a stopped one leaves nothing.
- **Its exported notes hold for as long as the key is down**: they loop. They died away after 2.5 seconds.
- **Its export says that Legato can't be written**. It wrote Sustain in its place.
- **Its notes no longer stick** when Lowest keyswitch moves onto a key you're holding.
- **A cell clicked in its library plays that layer**, wherever the mod wheel is.

## 1.1.3 (29 December 2026)

- **Instrument Creator plays chords** (0066): up to eight notes at once. It only ever played the last one. Chords are louder than single notes, so songs that use it may need turning down.
- **Instrument Creator never leaves notes stuck** when Play Mode changes, and its Play C4 no longer cuts off a C4 you're holding.
- **An aged Instrument Creator keeps each note's own tuning** in Mono, when you go back to a note still held.

## 1.1.2 (29 December 2026)

- **ScaleView follows the sustain pedal** (0249): notes the pedal holds stay ringed and named until it lifts.
- **ScaleView's chord names are steady** (0249). They flashed through other chords as your fingers landed.
- **A chord reads the same way in every key** (0249), in ScaleView and the chord lane. A few rare ones changed their root from key to key.
- **A doubled root is read rightly in the pentatonic and blues scales** (0249): B D G G in C major pentatonic is G, not G/B.
- **Two parts on different MIDI channels can hold the same note in ScaleView** (0249). One letting go took both away.

## 1.1.1 (29 December 2026)

- **An export that's stopped or fails leaves the file it was replacing as it was** (0246).
- **An export isn't made without its audio** (0246): what's missing is named. It went on in silence before.
- **Each song has its own autosave** (0246), even with the same name as another: File > Open an Autosave lists them. One opens as its own song, to save where it belongs.
- **After a crash, Kalibre offers the newest unsaved autosave** (0246).
- **Save As, cancelled, leaves the song where it was** (0246), and saving to another folder keeps the audio collected beside the song.
- **Long exports use far less memory** (0246): about 1 MB more for ten minutes, where it was 220 MB. Stems that add up too, now over an hour long as well.
- **A frozen track plays once its song's files are collected** (0246). It was silent.
- **A song's folder can be moved or copied to another computer and still find its audio** (0247). Its recordings went missing before.
- **Collect All Files keeps two different sounds with the same name** (0247). Two as long as each other became one, and the wrong sound played.
- **The audio of a song's other version is kept too** (0247), by Collect All Files, Archive, Relink, Save As and a moved folder. Only the version playing was.
- **A template of Tracks and Plug-ins has no music left in it** (0247): the other song version's was.
- **A template made with the music keeps its audio** (0247), and saving one with a name that's taken asks first.
- **A song whose file is deleted while it's open keeps its name and audio** (0247), and Save puts it back.
- **Opening a song that isn't there says so** (0247), not that its file is empty.
- **Long MIDI recordings keep everything** (0248). After a minute or two of a controller moving, the rest of the take was lost.
- **An archive that can't be finished leaves the one before as it was** (0248), and missing audio is asked about first. It was left out without a word.
- **A stem with nothing in it no longer deletes the one exported before** (0248). The message says which files are from an earlier export.
- **Several exports at once say which weren't made** (0248), not only what the last one said.
- **Relink Missing Files asks when there's more than one file of a name** (0248), with each one's folder and length, and Listen. It took the first.
- **Save As, when it fails, leaves where the song's audio is as it was** (0248).
- **Collect All Files says so when the song wasn't saved** (0248), and counts what's missing in the song's own folder too.
- **The sound thread never waits for memory as an interface starts** (0248).

## 1.1.0 (28 December 2026)

- **View > Theme Manager…** has every theme as a small picture of Kalibre; click one to use it (0244). It's in place of the Themes submenu.
- **Make a theme of your own** (0244): New Theme… in the Theme Manager. Pick the backgrounds, buttons, highlight, text and ten other colours, name it and save it. Words stay
  readable whatever is picked, and Kalibre's own devices and DAW Battle Pass follow it.
- **Ten new themes, making twenty** (0243, 0245): Pebble Lemon, Graphite Tangerine, Gunmetal Blue, Slate Mint, Ink Azure, Chalk Apricot, Concrete Green, Steel Turquoise,
  Linen Meadow and Silver Lagoon. Charcoal Pink, Olive Orchid, Bronze Teal, Sandstone Jade and Porcelain are gone; a Kalibre set to one opens in Midnight Yellow.
- **The earlier themes are easier to tell apart** (0243): stronger colours, and buttons of each theme's own colour. Midnight Yellow is as it was.
- **The words in text boxes follow Text Size** (0244).

## 1.0.5 (28 December 2026)

- **A SINE Player set to a combined articulation with nothing in it starts on one with samples** (0242), so it isn't silent. "Sustains + LEG" in some DAWprojects doesn't
  say which articulations it's made of. Songs imported before are put right too.

## 1.0.4 (28 December 2026)

- **SINE Players from a DAWproject no longer stay silent** (0241). Settings for instruments with combined articulations, such as "Shorts length CC", lacked a word SINE needs.
  Songs imported before are put right too, as each SINE Player loads.
- **An empty SINE Player gets the instrument its track is named after** (0241), as a DAWproject is opened or imported, when it's switched on, or as a waiting track is chosen.
  One whose samples aren't on the computer is left empty, and the message names its library.
- **A plug-in another program renamed is found** (0241): Studio Pro calls a second SINE Player "SINE Player 2".

## 1.0.3 (28 December 2026)

- **An empty Kontakt gets the instrument its track is named after** when it's switched on (0240): with Activate Plug-ins, with its own Activate, or as a waiting track is chosen.
  DAWprojects often have no settings for Kontakt, only the tracks' names. What isn't found, or is in more than one library, is named and left empty.
- **Loading a big Kontakt instrument no longer crashes Kalibre** (0240). It was dropped on Kontakt again while Kontakt was still loading it.
- **An AI agent gets the whole of a big song** from Kalibre: long replies were cut short.

## 1.0.2 (27 December 2026)

- **The track headers can be made wider or narrower** (0236): drag their right edge; double-click it for the standard width. Kept for next time.
- **Four more themes, making fifteen** (0238): Charcoal Pink, Olive Orchid, Bronze Teal and Sandstone Jade, a second light one. Kalibre's own devices follow them as they do the others.
- **Opening or importing a DAWproject says which plug-ins have no settings in the file** (0237), and so open empty. Nothing said so.
- **A plug-in's dangerously loud burst is silenced before it's heard** (0239), in exports too, and the message line says which plug-in it was. SINE Player's first moment can be one.
- **A plug-in that breaks inside a Container or an X/Y Morph is put right** and plays again (0239). It stayed silent before.

## 1.0.1 (24 December 2026)

- **Taking a plug-in off its track no longer crashes Kalibre** in two cases found by opening every plug-in on the musician's Mac (0235): while another plug-in's message is open (Roland's "not authorised"),
  and with Melodya, MIDIMutator and RapidComposer, which are now kept, hidden and silent, until Kalibre quits.
- **Melodya opened a second time** no longer grows its window until macOS stops Kalibre.
- **An AI agent is told when a message is open** in Kalibre, and changes nothing until it's closed.
- **On Linux and Windows the menu bar's menus open from the start**: none did until something had been right-clicked.
- **A MIDI file or a DAWproject opened from outside** (a file manager, a command line) opens as a new song, asking about unsaved changes first. Only `.kalibre` projects were taken before.
- **Kalibre builds with GCC 16** on Linux.

## 1.0.0 (24 December 2026)

- **Kalibre is version 1.0.0** (0234): in About Kalibre, on the Start Screen and in the Finder. About Kalibre, crash reports and a song's activity log say the build beside it. Everything below is in it.
- **A samples card or drive that's taken out and put back isn't read all over again**: its sounds are remembered, hidden while it's away, and only checked when it's back. One pulled out part-way through a scan no longer leaves its other sounds
  marked as unreadable for good (0094).
- **Exporting a DAWproject says which versions stay behind**: only the song version and track versions playing go, as before, but nothing said so.

## 24 December 2026

- **Kalibre compared with Cubase**, the same songs exported from both: [what was found](uat/2026-12-24-cubase/README.md). They sound the same: audio songs null to
  silence, and every volume matches to 0.012 dB. The DAWproject Kalibre wrote opened empty in Cubase, though:
- **A DAWproject from Kalibre opens in Cubase** (0225), with its tracks, plug-ins and their settings, clips, loops, warping, automation, tempo changes and master, and sounds the same
  there. What can't be carried is said when you export. Cubase's own folders open as folders in Kalibre.
- **Kalibre compared with Bitwig**, the same way: [what was found](uat/2026-12-24-bitwig/README.md). They sound the same, by DAWproject or built by hand, every volume to 0.001 dB. Four faults in the DAWproject
  that only Bitwig shows (plug-in settings from an earlier song; tempo changes, gradual ones and time signature changes in the wrong place), all mended since:
- **A DAWproject for Cubase, and one for other programs** (0227): two buttons in File > Export…, as Cubase and Bitwig read tempo changes differently. Tried in both: tempo and time signature changes land where they should, and each song has its own
  plug-in settings. Bitwig still gets a fade's length wrong after a tempo change; no file can mend that.
- The Linux thread check builds again.
- **Recording, surround, modulators, Several at Once, the Clip Launcher and the browser's preview measured**: [what was found](uat/2026-12-23-audio/README.md#part-two-recording-surround-modulators-several-at-once-the-clip-launcher-and-the-preview).
  Thirteen findings, all mended the same day (0228):
- **A recorded take lands where you played it**: the sound card's delay and your plug-ins' are allowed for, for audio and for MIDI.
- **Surround**: a frozen or bounced track is heard where it was; an MP3 has every speaker's sound, folded down to stereo; loudness is measured over every speaker; a stereo sound keeps its left and right; and fully left, ahead,
  is the left speaker.
- **The Clip Launcher is clean at any tempo**, and its clips' first hit is there when the song starts. A clip whose end doesn't lead into its start keeps the two apart.
- **Modulators are in time with the song** whatever the buffer, envelopes start on their notes, and two exports are the same. Joined-up notes no longer let an envelope go.
- **Several at Once says when a mix clips**, and when it's at another rate than the song's.
- **A sound heard in the browser with Sync comes in on the beat**, and one stopped or changed for another doesn't click.
- **Every note is played on its very sample**: now and then one came a sample early (part of 0221).
- On Linux, a background job that's stuck and has to be stopped by force is waited for until it's really gone.
- GitHub makes the Mac app on macOS 26 now, as it had no macOS 15 machines to give.
- **A sound file cut short is silent past its last sound** on the Mac, where the piece before the cut was heard over and over to the end; and an MP3 named as another kind no longer
  ends with a few stray samples (0226).
- The Mac tests have answers of their own for macOS 26, each measured against macOS 15's first (0226).
- **Kalibre compared with Fender Studio Pro**, the same way: [what was found](uat/2026-12-24-studio-pro/README.md). They sound the same: the volume to 0.001 dB, audio songs null to -165 dB, and the balance of
  Kalibre's, Studio Pro's, Cubase's and Bitwig's exports is the same from bottom to top. Each program's own DAWprojects were brought back into Kalibre too. Eight findings, all mended since (0229):
- **MP3s are cleaner**: a new encoder puts the noise every MP3 adds where the sound hides it. At 128 and 192 kb/s the top is no longer 1 dB too loud, and a sharp start no longer has noise before it. Measured, it's the equal of LAME, and better than
  Studio Pro's at 320.
- **DAWprojects from Studio Pro and Cubase keep their effect channels**, and Studio Pro's audio clips their length. Nothing is said to be missing when nothing is.
- **Exporting a DAWproject says which sample rate to set in the other program**, as the file can't; Studio Pro always opens one at 44.1 kHz.
- **The Export Queue's messages are shown whole**, and a mix that clips also says when it's not at the song's sample rate.
- **The first time Kalibre opens, the computer's sample rate is left as it is.**
- The audio UAT's most exact checks repeated on GitHub's own Mac app (Build 957): the same results.
- **Every picture in the User Guide and on the main page that KalibreRender can draw is taken again**, in Kalibre's look of today. KalibreRender draws an orchestral sketch with its questions and menus too
  (`tools/RenderSketch.h`), and `tools/guide_pictures.py` puts them all in place.
- **Chords and scales found much better** (0232): a tune's passing notes, broken chords and walking basses no longer make chords of their own, and a progression's key is told by its chords as well as its notes.
- **Detect Chords and Find the Scale work on audio**, on MIDI, or on both together (0232). Audio is listened to in the background.
- **A chord typed over a detected one changes the music** (0233): double-click it in the Chord lane, type another and choose Change. MIDI notes move to it, and in audio only the notes that differ, so C can become Cm. One undo step.
- **The Start Screen** (0230): a new project, the ten last worked on, templates, and whether there's a newer Kalibre. A new project asks where to save first. Turn it off with Show at Start; File > Start Screen shows it at any time.
- **Every message shorter and impersonal** (0231), by Apple's guidelines: "Save project?" in place of a sentence.
- Midi Suggester's engine is up to date, with the same chord and key finding; Midi Suggester, Midi Variator, Noterator and Miderator have it too, a pull request each.
- **Chord and key detection compared with Cubase, Studio Pro and Bitwig**: [what was found](uat/2026-12-24-chords/README.md). Kalibre finds the most from audio, in arrangements and for keys; on rare chords
  the three are level; Bitwig has none.
- **Every chord name Kalibre writes, it reads** (0233): CminAdd9, Fmin6/9, AminMaj7 and some 2,800 more can be changed, played and fitted to. C11 has no third, as it's usually played.
- Templates are listed by name, on the opening screen and in File > New from Template (0230).

## 23 December 2026

- **Predictive MIDI** (0224): put notes in the piano roll, and how they might go on is shown darker after them, in key and in the same rhythm. Tab keeps it,
  Option-Tab has another idea (Shift+Tab on Windows). Off until you turn it on: **Track > Predictive MIDI**.
- **Random names for new tracks** (0222): "Velvet Harbour", not "Track 5". Off until you turn it on: **Track > Random Names for New Tracks**.
- **The chosen track, taller** (0223): twice the standard height while it's chosen. Off until you turn it on: **View > Taller Chosen Track**.
- **A UAT of the audio and every export**: [what was found](uat/2026-12-23-audio/README.md). All 22 fixed since (0221):
- **MP3s of loud bass are clean**: they were garbled. MP3s start on time, loop without a gap, and keep under -1 dB when made to a loudness.
- **Kalibre Sampler is clean at any pitch**: it was dull and gritty away from the sample's own rate.
- **A note that fell exactly between two blocks of sound was lost** now and then, mostly at tempo changes. None are.
- **Freeze keeps Polarity right, and long tails whole.** If you'd frozen a track with Ø on, unfreeze and freeze it once.
- **Bounce in Place keeps the volume, pan, mute and send automation**, and long tails.
- **Granular, Spectral and Voice hold their pitch**, Voice its loudness too, and a stretched clip split in two has no click at the cut.
- **Every clip has its waveform**, as long as the clip, whatever the sample rate.
- **The Mix… and Every Track… ask the bit depth.** AIFF and FLAC are 24-bit at most, and have the song's details in them.
- **Stems That Add Up**: The Rest holds only the master and shared effects, with plug-ins that never play twice the same too.
- **Every Track makes no silent files**, and two tracks of one name are two files.
- **Kalibre says** when an export's rate isn't the song's, which queued exports their peaks kept quieter, that a frozen track's devices are frozen, and that Warp Off keeps a clip's transposing for later.
- **A waveform lights up where the playhead has just been**, fading behind it (0212).
- **The sample editor's waveform follows the clip's gain**: Normalise makes it taller there too, and the
  spectrum brighter.
- **Every new track has a colour of its own**, picked at random, however the track's made; its clips wear it. No
  colour comes twice until all are used, and none is the grey.
- **Sixteen track colours**, not eight.
- **The sample editor's waveform is in its track's colour**, as the piano roll's notes are.
- **Clips have a slight gradient, and are solid**; the ones you've selected are 20% see-through, so the bar lines show through them (they were all 15%).
- **Notes, drum hits and waveforms in the lower zone have a slight gradient too.**
- **A map of what's in the browser** (0213): **Map** in Plug-ins, Presets, Patches and Sounds opens it all in a
  window to move around in, like a galaxy: plug-ins with their pictures, patches and presets by name, sounds with
  their waveforms, each beside what it belongs with. Drag, pinch, click to hear, double-click to use.
- **Track colours are stronger**, near the primaries, not pastels (0215): sixteen, chosen by the musician. Clips, notes in
  the piano roll, the sample editor's waveform and the mixer all have them, and so do hits in Drums, Steps and the Euclidean sequencer,
  which were the theme's yellow. Songs you've saved open in the new ones.
- **Notes, waveforms and note names are all black in a dark theme and all white in a light one** (0215). The track colours go with the theme:
  lighter in the dark ones, deeper in Porcelain; a track keeps its place in the sixteen.
- **The browser's maps are in the theme's colours**, and change with it; pan one and its stars trail a little, then swing to rest.
- **Notepad, a new device** (0216): **+ Add > Kalibre > Audio Effects > Notepad**. Type notes into it; they're saved with the project and there when
  you open it again. The sound passes untouched.
- **Track presets by a right-click, and in the browser** (0217): right-click a track > **Save as a Track Preset…** (plug-ins and settings,
  no clips); the browser's **Presets** tab lists them in every project: double-click to add one. Saving over one now asks first.
- **Three more ways to warp** (0219), in a clip's Warp menu: **Beats** moves each drum hit and leaves its sound alone, **Voice** keeps a singer's
  character when the pitch moves, **Texture** makes pads from grains you shape (Warp > Texture…).
- **Spectral is the same every time**: past double length, an export was never quite what was heard.
- **Sample rate conversion is far better** (0218): files at another rate than the song's keep their top end and gain no false tones,
  in clips, Drums, Drum Pads, the Clip Launcher and the browser. They're on time to the sample, too (they came 2 late).
- **Repitch is clean**: it held and jumped, which made high sounds into noise.
- **Files longer than half an hour play to their end.**
- **A full UAT of Build 946**, with a song made for it: [what was found](uat/2026-12-23/README.md). All of it fixed since:
- **Choosing a Kontakt track no longer freezes Kalibre for ten seconds**: its window is made once, not three times.
- **Automation in Touch goes back to the lane** when you let go.
- **Exporting every track is quicker**: only what's heard in each file is played.
- **Kalibre does less when nothing's playing**: only what changes is drawn, and Reese Basser, EQ Drawer and
  Waveshape Drawer rest when silent, as do plug-ins after them.
- **Turning a knob on one of Kalibre's own devices can be undone** (0214).
- **The mixer's sends have places of their own**, clear of the fader and meter, however low the mixer is.
- **Scrolling sideways over the mixer moves the mixer**, not a fader or knob.
- **"The Mix at -14 LUFS" is a file of its own**, and Kalibre says when the peaks kept it quieter than that.
- **A song isn't "Edited" just because it was opened.**
- **New and opened songs start at the start**: first track, first bar, the playhead and the loudness readings too.
- **Duplicating the same clip twice** puts the second copy after the first.
- **Transient Shuffler puts a sample in the row it's dropped on**, even as soon as its window opens.
- **The sample editor shows a Reversed clip backwards.**
- **The Clip Launcher's rows can be read** at the rack's usual height.
- **An empty list in the browser says why**, and its buttons' names fit when it's narrow (on Windows too: **Listed** is the short name for each library's own order).
- **Linux: a note's or clip's shading stays inside it.** It spilled a few pixels onto the grid beside it.
- **Send To works on every chosen track.** Unfreezing done for you takes no step in Undo. A factory preset is ticked only
  while its knobs are as it set them. No more "-0.00". A menu low on the screen opens upwards. Strips that scroll into sight
  don't flash old levels. File > Open twice shows the one panel.
- **MIDI, MusicXML, DAWproject and Final Cut XML are named after the song**, and a DAWproject has the song's sections, as markers.
- **Two articulation maps with one name are told apart** by the keys they start from.
- **An AI agent's list has each of Kalibre's own devices once.**
- **Kalibre says when something can't be saved** (0220): a recording that can't be made or that the disk stops taking, an autosave, a backup, an
  export, a freeze or an edited clip. Exports used to say "Exported" with only some of the song in the file.
- **A moment the disk can't keep up with while recording is silence**, so the rest of the take stays in time.
- **A song with odd characters in its names saves**: an imported DAWproject's could stop it.
- **MIDI files hold everything that's played** (File > Export… and Import…): controllers, pitch bend, pressure, programs and track names, not only notes.
- **The sustain pedal works in Kalibre Synth and Kalibre Sampler**, and the Synth's vibrato is smooth at every buffer size.
- **A plug-in that breaks goes quiet by itself**, and the message line says which, with Load Again. It could silence the whole song before.
- **Edits are far quicker with heavy plug-ins**: with 16 SINE Players in the song, 16 ms where it was 362.
- **Reese Basser 1.5**: Hard Sync is cleaner on high notes.

## 22 December 2026

- **A wide plug-in played apart is shown whole in the rack**, shrunk, as when it isn't apart
  (HALion 7's kind was squeezed and cut short). Only with plug-ins set to run apart.
- **Look Again in the Patches tab no longer closes Kalibre** when it finds fewer patches
  than before (a drive not connected, a library taken out). The list was drawn again a moment
  before its rows were worked out from what was found.
- **Dead code taken out** (0211): functions and variables nothing uses any more, most of them
  left behind by JUCE's going. Nothing looks or sounds different.
- **The devices have Kalibre's themes in REAPER too** (0210): each of the family's
  scripts has the eleven themes in its View or Options menu, fades what a
  click changes, and has no line under a chosen button. In Kalibre nothing looks different: it
  still does the colours and the fades itself, and the scripts leave them to it.
- **The mixer's version buttons (1 to 4) back on Windows and Linux.** Build
  943 didn't draw them there: those compilers work a line's parts out in
  another order than the Mac's. `tools/argument_order.py` finds any other
  place like it (there's none).
- **The user guide's pictures taken again** with the new look: 77 of them;
  the menus and small cut-outs are still the old ones. The picture maker
  waits for no animation now, and keeps the patches on the computer it runs
  on out of the pictures.
- **The settings windows made the new way** (0209): each says what it shows in
  one place, and the framework keeps the screen matching. They look and
  work as they did.
- **Undo is seen on a modulator's knobs** (0209): the sound went back but the knob stayed
  where it was dragged. The device rack's panels (the buttons over each device, the modulators, the
  Note Splitter) are made the new way.
- **A send's knob in the mixer can be dragged** (0209): it let go after the first small
  move, because its strip made it again at every change. The mixer's strips are made
  the new way, which cures it, and a mixer of a thousand tracks opens sooner.
- **The browser made the new way too** (0209), and its Sounds tab. With no folders
  chosen yet, the Sounds tab says what to do: those words were hidden behind the list.
- **A MIDI port that's unplugged stays chosen in the Studio window** (0209):
  changing anything else there used to forget it. It's shown as Not Plugged In.
- **A screen reader hears the settings windows' words** (0209), not only their
  controls.
- **What's playing lights up** (0207): a note gets a little lighter while the
  playhead's on it and fades just after, as in the scrolling piano videos: in
  the piano roll, the drum, step and Euclidean sequencers, and the
  arrangement's clips; a sample is lighter for as long as it plays. Nothing
  muted, or left out by a Solo, lights up. Only the drawing changes.
- **Everything added or taken away is seen to come and go** (0207): drum hits,
  steps and Euclidean hits; clips, markers, sections, chords, tempo and
  automation points (the line bends to where it's going) and warp markers;
  the lanes above the tracks; controller lanes, and a note's articulation;
  notes in Notation; mixer strips and sends; LFOs in the rack; rows in the
  browser and the settings windows' lists; a message. Splitting, gluing, and
  copying by dragging are there at once: you've seen them already.
- **Add Drum in the Euclidean sequencer scrolls to the drum it added** (0207):
  it could be out of sight.
- **The browser has a new look, and moves** (0207), the first panel to: its
  tabs are one strip, with the accent sliding to the one chosen; pages come in
  from that side; headings turn and open; rows and buttons light up as the
  pointer passes. A fifth of a second at most, and none of it with the Mac's
  Reduce Motion on.
- **The rest of Kalibre has the browser's look and movement** (0207): the
  lower zone's tabs, the Sample Editor's and Notation's, the settings windows,
  and every button in the main window.
- **What you add, delete, open and close is seen to** (0207), a fifth of a
  second at most, the edit itself made at once: notes grow in and fade out;
  a waveform is drawn along its clip the first time it's read; Retrospective
  Record's clip comes in from its first note to its last; tracks, folders,
  takes and automation lanes open out and close up; devices in the rack slide
  along to make room or close a gap; a favourite's star fills in; Play, Record,
  Loop, Mute, Solo and the rest light up from their middle and give a little
  when pressed.
- **Kalibre's devices move too** (0207): a click in Audio Drawer, Good Idea,
  MIDI Production Center and the family's other scripts passes from the
  picture before to the one after; Instant Virtual Instrument's buttons light
  up as Kalibre's do; drum steps, pads, the Clip Launcher's clips and
  ScaleView's scales fade from one to the next. Dragging and drawing follow
  the hand as before. Other makers' plug-ins are as their makers drew them.
- **Two devices that didn't fill their windows** (the musician, seeing the
  tests): Midular drew itself at half its size on a sharp (Retina) screen; the
  Drum Machine's steps stopped partway across, and now go to the edge.
- **The settings windows' lists grow with the text size** (0207), as the
  browser's do.
- **The word in an empty search box follows the theme** (0207): it kept the
  first theme's grey until Kalibre was opened again, all but unseen in
  Porcelain; in the browser, the Plug-in Manager and the Articulation Manager.
- **The browser's rows grow with the text size** (0207): at 150% and 200%
  their words were cut until Kalibre was opened again.
- **Automation costs less** (0206): a plug-in is called again within a block
  only where one of its lanes changes, and the engine reads lanes and tempo a
  stretch at a time; the same sound to the bit. 128 tracks with six lanes and
  two LFOs each: 22 to 25% where it was 31 to 35%.
- **Playing ahead keeps out of the block's way** (0204): with no time to spare
  it had made a big song slower; now it costs nothing then.
- **Every device follows the theme** (0205): Instant Virtual Instrument and
  ScaleView, which stayed in Kalibre's first colours, take the theme's; what's
  chosen in the family's scripts is the theme's accent itself (it was washed
  out nearly to white in most themes, and nearly black in Porcelain); a
  device in a window of its own changes with the theme too.
- **DAW Battle Pass follows the theme** (0205), also while it's open. Its
  coins stay gold and its rarities keep their colours, whichever theme it is.
- **No line under a chosen button in the devices** (0205): the colour says
  it. MIDI Production Center's chosen tab is red, as its chosen buttons are.
- The full UAT of Build 935, the first Kalibre with no JUCE and under the
  GPL v3, on the Mac: [what was found](uat/2026-12-22/README.md), beside
  16 December's row by row. Seven of that day's nine faults are gone or
  weren't seen again; eight new findings, none fixed yet (the musician
  chooses): Kontakt's window a black dot and a crash on quitting after it's
  shown, MP3s 1 dB loud, XO tiny in the rack, and four smaller.
- **Its first seven findings fixed**, each from a test that failed first:
  - Kontakt 8's window is its real size, in the rack and in its own window
    (it was a black dot).
  - Kalibre no longer crashes as it quits after Kontakt's been shown: each
    VST3 is told the program's ending, as the standard asks.
  - **MP3 exports are as loud as the song** (they were 1 dB louder, as
    shine's always were), and a 32 kHz song at 192 kbps no longer makes a
    file nothing can play.
  - XO, and other plug-ins that draw with OpenGL, fill their place in the
    rack, sharp, from the first time they're shown.
  - A song with Kalibre Drums or Drum Pads isn't "Edited" just by being
    opened with a sound card not at 48 kHz.
  - An agent asking for an Ogg or Opus export is told Kalibre doesn't
    write them (it got a WAV with the wrong ending).
  - An Audio Unit's knobs read right from the start (AUReverb2's mix said
    50% when it was 0.5%).
- **Hundreds of tracks at a low buffer, the first part.** At 64 samples the
  musician's 282-track template, every instrument loaded, dropped a fifth of
  its blocks stopped and 1 in 15 with 40 tracks playing; now none:
  - Plug-ins with nothing to play rest (0202): VST3, Audio Unit and CLAP, from
    ten seconds after they fall silent (half a minute for those that say they
    never do). They wake in the very block a note, sound, knob, patch, Play,
    Stop or jump comes. Not while their window is open or a song is exported.
  - Kalibre's own work for a silent or still track is much less (0203), the
    sound the same to the bit.
  - KalibreBench can measure a real song or a mix of real plug-ins (`--song`,
    `--mix`), with loading as needed on or off.
- **The second part: tracks nobody's touching are played ahead** (0204). At
  buffers up to 256 samples, while a song plays, each track you aren't
  playing, recording or looking into has its plug-ins played up to 43 ms
  early, by cores with time to spare; faders, sends and the master still
  answer at once, and the sound is the same to the bit. A mix of 36 tracks
  with 113 plug-ins at 64 samples: 66% of each buffer's time became 13%, and
  its late buffers none. The template, playing with every instrument loaded:
  35% became 10%.
  - KalibreBench no longer crashes as it closes after playing Kontakt (it
    tells each VST3 it's ending, as Kalibre does).
- **Every installed plug-in opened, one at a time** (415 on the musician's
  Mac: in the rack, the rack made taller, in a window of its own, back, and
  taken out while playing): [what was found](uat/2026-12-22/PLUG-INS.md).
  Mended, each from a test that failed first:
  - Shown whole in the rack: HALion 7, HALion Sonic, Groove Agent SE (cut
    off below), DS Thorn, DS Tantra 2, Riffer, Unfiltered Audio's (moved
    down or cut), Trinity Shaper, ShaperBox 3 and MidiShaper (tiny in a
    corner until the rack was made taller).
  - Melodya and MIDIMutator no longer shrink to nothing in the rack, then
    crash Kalibre.
  - IHNY-2 (Baby Audio) plays; it crashed Kalibre as soon as sound began.
  - Taking out an ARA plug-in (Instrument X, Synthesizer V Studio 2) no
    longer crashes Kalibre.
  - An Audio Unit's window closed and opened again at once is its own
    again, not the Mac's plain panel.
- Build 937, failed on all three, read and mended, each fault from a test
  that failed first:
  - A plug-in that says its window's size only once it's shown (Kontakt 8)
    could be held at 10 by 10 on some screens: the rule that refuses HALion's
    cut-off height now refuses only a shorter window, not a taller one.
  - On Windows a VST3 known by its folder and by the file inside it was
    started twice, and told to end twice; now once, whichever way its path
    is written.
  - On Linux the test of HALion's window expects it whole at its own size, as
    a plug-in's window can't be shrunk there (0139).
- **One note of a chord bends by itself in more plug-ins** (0208): on a track set
  to MPE, a CLAP or VST3 with note expression of its own is told each note's
  bend, pressure and slide its own way: Serum 2 bends each note exactly, where it
  bent a third of a semitone and lost the song's first note. Plug-ins that take
  MPE, and every other track, hear what they always have.
- **Starting playback exactly on a note no longer misses its articulation**
  (0208): the switch goes a moment before the note, and starting on the note (or
  looping back to it) jumped over it, so it played with the last articulation
  used. The same for an MPE note's first bend.

## 21 December 2026

- **Kalibre looks like Kalibre again** (found on trying Build 933, the UAT's
  start). Since Build 905 (19 December, when the app's own start replaced
  JUCE's) nothing switched Kalibre's own look on in the real app: words cut
  to "…", black track names, a white browser list, blue for on, grey knobs
  with no pointer, on all three systems. The tests and pictures each switch
  it on themselves, so none of them showed it. The main window now brings
  the look with it, and a test opens it as the app does and compares every
  point. No JUCE in it
  ([before and after](uat/2026-12-21/01-look-before-and-after.jpg)).
- About Kalibre no longer closes Kalibre: with the look back, the question
  window's words were measured a byte at a time (new in the GPL v3
  rewrite), and part of a "…" is no letter. Any long question with an
  accent, a curly quote or an ellipsis in it could have done the same.
  Words that aren't whole text at all (a plug-in's odd name) can't crash
  the Mac's drawing either.
- A question's main button has its white ring again, as in JUCE's day: the
  one Return presses, or the first when none is Return's (Return did
  nothing in the Export Queue).
- Apple's own Audio Units (AUDelay, AUReverb2 and the like) show in the
  rack: their windows stretched with what held them, and Kalibre grew that
  to fit, each making the other bigger for ever, until the rack shrank them
  to a line ("0% to fit") and Kalibre used a whole core doing nothing.
- Behind an Audio Unit's window is the Mac's own dark window colour in dark
  mode, not white (the musician's choice): AUReverb2's words were white on
  white, as they were with JUCE. Light mode is as it was, and it changes
  over as the Mac does.
- The test that Licences.txt names Kalibre's licence reads Windows' line
  ends too (Build 932 failed there: the file was right, the test, new that
  day, looked for the Mac's line ends only). Nothing in Kalibre changed.
- Build 926 found that Opus files written on Windows come out a few bytes
  apart on Intel and AMD processors (the Opus library's quick approximate
  sums round apart on the two; not heard). Both makers' answers are to be
  kept, and CI now saves a machine's answers where they differ, for its
  first Intel run's to be kept (docs/framework/audio-files.md).
- The step view's Random on a bass track keeps the tune in the bass's octave
  every time: the octave is now chosen from the notes its steps write (a
  tied run one note), not from the whole tune Good Idea made (about one tune
  in fifteen was written up to 10 semitones off; found by Build 928's run, a
  test that failed first).
- Intel's Opus answers kept beside AMD's for Windows, from Build 929's run on an
  Intel machine (three sets: made-up files decoded, every kind of file read,
  Ogg Opus written); the tests take either.
- zlib (zips, squeezed data and pictures) updated to 1.4, and LV2's
  libraries (finding, opening and saving LV2 plug-ins) to their newest:
  LV2 1.18.10, lilv 0.28.0, serd 0.32.10, sord 0.16.22, sratom 0.6.22, with
  zix 0.8.2, the small library they now stand on. Mostly safety fixes for
  broken files; nothing should look or sound different. Zips and an LV2
  plug-in's saved settings are written to the same bytes as before (the
  newer serd leaves off the last blank line, which Kalibre puts back).
- nlohmann/json kept (the musician's choice).
- Kalibre is under the GNU General Public License, version 3, no longer the
  AGPLv3 (0201): About Kalibre and Licences.txt say so. So are all the
  family's devices: Audio Drawer, Waveshape Drawer, Audio Gen, Good Idea,
  Filter Drawer and EQ Drawer moved from the AGPLv3 to the GPL v3 in their
  own repositories and came in with it (only their licence files changed;
  they play as before), and the seven built into Kalibre's own code already
  had the GPL v3 in theirs. Every family engine in Kalibre is up to date
  with its repository. First the parts of
  Kalibre written after JUCE's code (about 70 files) were written again, a
  part at a time, each passing the same tests: the tool that builds LV2's descriptions into Kalibre; the
  owned list, envelope, gain, lock-free queue, base64 and resizing; the MIDI
  buffer, message, file and live collector (the tests' own copy of JUCE's
  collector replaced by its answers, kept); the audio buffer, the crossover,
  FFT and resampler, the parameters and the speaker layouts; JSON, XML, the
  settings file, the byte streams, zips and zlib's streams, the sockets and
  OSC; files and folders, messages and timers, real-time threads and the
  app's loop on each system; WAV and AIFF, FLAC, Ogg Vorbis, Opus and MP3, and the Mac's and Windows' own decoders; the device manager and Windows' sound cards; the shapes the views draw, the colours and the fitting of words, the screens and the clipboard, what a screen reader is told; the buttons, sliders, combo boxes, labels, scroll bars, lists, text boxes, the question window, the menu bar, the drawn menus, the tree, the drawn Open and Save panel, the theme's look, Instant Virtual Instrument's keyboard and the window itself; then the engine: a device's panel, the list of its controls, its sets of channels, ARA's document model Instant Virtual Instrument's settings, the LADSPA host, the LV2 and VST3 scans, the read of a sound file and the LV2 plug-in itself; the test plug-ins are in their own words too, and the libraries Kalibre keeps (FLAC, Ogg, Vorbis, Opus, zlib, the VST3 SDK) are their makers' own files again, and the test plug-in's Audio Unit is on Apple's newest SDK (1.4.0); last, the rest: the clock, addresses, programs, the tree, the maths helpers, numbers read from text and written short, keys' names, the MIDI ports on Linux and Windows, the graph and the sound player, the Open and Save panels, the three systems' windows and Windows' screen reader, and VST3 and Audio Unit hosting (its MIDI and right-click menu new code, the same events as before). Every test passes unchanged
  (the live collector's, new today, mended for Windows and Linux: its kept
  answers were the Mac's, which rounds a multiply and an add once).
- An Ogg or Opus file's title, artist and other tags with accents or
  symbols read as written: "café", "♫ tune", not "cafÃ©" (JUCE read them a
  byte per letter, and Kalibre kept that until now so the two matched).
- Spectral warping puts every sound at its moment again: Kalibre started
  Signalsmith Stretch on the audio just before a clip instead of the
  clip's own first moments, so in Spectral mode everything came about
  60 ms late (more when stretched; at exactly half speed it happened to
  cancel out). Now each sound lands within half a millisecond of where the
  tempo puts it, as in Repitch, transposed or not.

## 20 December 2026

- Kalibre has its own MP3 encoder (0200), written after shine's step for
  step: it writes shine's bytes exactly (264 test encodes at every rate
  and bitrate, mono and stereo, on the Mac, Windows and Linux). MP3
  export now uses it, writing the same files as before, and shine is no
  longer downloaded: its answers are kept on each system, and its authors
  credited in Licences.txt.
- On Windows, Kalibre asks again for sharp drawing on high-resolution
  screens (per-monitor DPI awareness), which JUCE used to ask for: found
  by the second check of the plan (`docs/research/STAGE-6-PLAN-AUDIT-2.md`).
- What Build 917 found, each explained: the tests' kept answers for
  Windows' scans and ARA sizes, and Linux's two sets of Opus answers, now
  hold what JUCE gave there; two tests wait as a host would.

- JUCE is gone from Kalibre (0199 layer 7, piece 9): the build no longer
  downloads it, and nothing in Kalibre, its tests or its tools uses it
  (`tools/juce_uses.py --everything` says 0). Before it went, CI's runs
  (Builds 910 to 915, the last with JUCE) wrote down JUCE's answers on Windows, Linux and the Mac
  where each system's own differ, and the tests now hold Kalibre to
  JUCE's answers kept in `Tests/App/References/`. Gone with it: the
  tests' JUCE side (`Tests/App/JuceSide/`, every test's live comparison,
  the `KALIBRE_TESTS_ASK_JUCE` switch), the test plug-ins JUCE made
  (Kalibre's own made ones stay, held to JUCE's made ones' answers), and
  the tests that only compared JUCE's own carrier for Kalibre's views,
  JUCE's own question window and JUCE's font heights. JUCE's build
  settings (its compiler flags and warnings) are Kalibre's own now
  (`cmake/App.cmake`). The ARA model's comparison with JUCE's is kept as
  JUCE's story (`References/ara/model.txt`). Kalibre's licence file no
  longer carries JUCE's (and HarfBuzz's, SheenBidi's and the image
  libraries' it brought); it still credits the code that follows JUCE's.
  Nothing changes in what Kalibre does.
- What the last runs with JUCE found on Windows and the Mac (0199 layer 7,
  piece 9, Builds 911 to 915): on Windows a long name cut short to fit
  keeps the space before its "…", as it did with JUCE ("0.0000000 …"),
  and the number pad's Delete key is written "delete" in Keys, as JUCE
  wrote it there; on the Mac a sound card's list of sizes is never spoilt
  by a device with no name that macOS shows for a moment while a joined
  device is taken down. Kalibre now builds the LV2 hosting libraries
  (lilv, serd, sord, sratom) and four VST3 SDK files itself
  (`KalibreLv2Libs`), which JUCE's library used to build. For the tests:
  Windows gives the test program 8 MB of stack, as the Mac and Linux do; a
  test there may run 10 minutes; and a picture's pixel differs from JUCE's
  only where no pixel within one matches it (edge smoothing set aside).
- What Build 916 found, the first run with no JUCE at all (0199 layer 7,
  piece 9). A Debug build is called one again, as it was while JUCE's
  build settings said so (`DEBUG` and `_DEBUG` in Debug, `NDEBUG` in
  Release, now Kalibre's own `kalibre_config_flags`): Linux's Debug build
  had none, so it counted as a Release one. Windows builds the LV2
  libraries in, not as DLLs. And for the tests: the scans' kept answers
  name the test plug-ins' version as "the build's" (they take the build's
  number, so Build 914's kept answers could never match Build 916's);
  LADSPA's name the library's file time as such, not Build 915's; on
  Linux the latency the test plug-in tells, from its own thread, is
  waited for before it's read, as a host gets it (JUCE's hosting had
  made the test's thread the plug-in's, so it came at once); Linux's
  Debug build is held to JUCE's Opus answers from its Release build, the
  ones Kalibre's gives (JUCE's own Debug build answered 170 made-up files
  differently from its Release one; Kalibre's Debug and Release answer
  alike); two pictures' strongest inks agree if they do read from every
  colour or from colours of 3 pixels or more, so one pixel of a letter's
  smoothed edge doesn't decide (the piano roll's on Linux); and
  the timers' count at 50 ms is held within a fifth of JUCE's kept one,
  as at 10 ms, since JUCE's no longer runs in the same second. A kept
  answer that differs and is kept as a fingerprint now prints its words.
  Nothing changes in what Kalibre does.

- `tools/juce_uses.py --everything` counts only what's really JUCE's (0199
  layer 7, piece 9): it skips `/* */` comments and raw strings as it did
  `//` ones, takes kf's own helpers of JUCE's names (its `roundToInt`) and
  Kalibre's own functions of them as Kalibre's, leaves out the libraries
  JUCE carries (Opus's types) and, file by file, words that are another's
  there (X11's `KeyPress`, Apple's `AudioUnitEvent`), and keeps JUCE's
  names in `tools/juce_names.txt` (1,500, from JUCE 9.0.5's headers), so
  it still counts once JUCE's download has gone. What's left: 2,872, all
  in the tests' JUCE sides but one (`AraModel.cpp`'s switch for JUCE's ARA
  hosting), against 3,116 before.
- The combo box test's list without JUCE (0199 layer 7, piece 9): the
  list that "didn't open on the first click" was the test's slip, not
  Kalibre's. Without JUCE, nothing ran between Return opening a list and
  the test hiding it, so the list opened after all (as JUCE's own does in
  that order, checked) and the next click found the box still open. The
  test now waits for the list, as its JUCE side always did. Nothing
  changes in Kalibre.
- The pictures in the user guide and the benchmark are drawn as Kalibre
  draws its windows now (0199 layer 7, piece 8, step e): KalibreRender
  and KalibreBench show the main view in a window of Kalibre's own, as the
  app does, and questions in windows of their own over it, where JUCE drew
  them before. The test program runs on Kalibre's own message loop when
  JUCE isn't there to compare with. JUCE's half of the app (its window,
  its look, its drawing, its message loop) is out of Kalibre: what's left
  of it lives with the tests that still ask JUCE what it did, until
  JUCE's download goes. The benchmark's window numbers are the system's
  own drawing from now on, so they aren't comparable with earlier builds',
  and its `ui.type` (JUCE's text box) is gone. Nothing changes in Kalibre
  itself.
- Kalibre writes Ogg Vorbis and Opus files itself, byte for byte as JUCE
  did (0199 layer 7, piece 8, step d): `kf::audio::Writer::oggVorbis` and
  `Writer::opus`, on Kalibre's own copies of libvorbis and libopusenc (the
  latter copied from JUCE's into `ThirdParty/codecs/opus/libopusenc`, and in
  About Kalibre's Licences…). The tests make their Ogg and Opus files with
  them now; nothing in the app writes them yet. Found by its test: a FLAC
  writer that couldn't start left an empty WAV header behind; now nothing.
- The audio-file tests no longer need JUCE (0199 layer 7, piece 8, step d):
  every test file is written by Kalibre's own writers, each reader's answers
  are a line a file, and JUCE's are kept for each system in
  `Tests/App/References/audio-files/`. Found by them: a WAV written with ASWG
  tags ("project", "category" ...) left them out; Kalibre writes them in an
  iXML chunk now, as JUCE did.
- The Instant Virtual Instrument tests no longer need JUCE (0199 layer 7,
  piece 8, step d): the JUCE-made original's answers (its sound, settings,
  words, layout and four pictures of its window) are kept for each system
  in `Tests/App/References/ivi/`, and Kalibre's copy is checked against
  them. Nothing changes in Kalibre itself.
- The last of the "JUCE gone" tests no longer need JUCE (0199 layer 7,
  piece 8, step d): plug-in descriptions, lists and scans, the sound
  player and a named font keep JUCE's answers for each system. Nothing
  changes in Kalibre itself.
- The plug-in hosting tests (VST3, Audio Units, CLAP, LV2, LADSPA, ARA,
  plug-ins apart, the family's devices) no longer need JUCE (0199 layer 7,
  piece 8, step d): what JUCE's hosting played, said and drew is kept, its
  sound as a fingerprint of every sample, a file per system, and Kalibre's
  own hosting is held to it. Nothing changes in Kalibre itself.
- Most of the other app tests no longer need JUCE either (the engine, the
  track kinds, the pictures, the windows, the library, the drums, the
  agents, the sound cards): sound files, states, zips and times on
  Kalibre's own, JUCE's answers kept where they're the same on every
  computer, and asked of JUCE while it's here where they're the
  computer's own (its sound cards). Nothing changes in Kalibre itself.
- The arrangement, the piano roll and the meters are drawn by the graphics
  card again when that's the quicker. JUCE's window had done it, and since
  piece 7 took that window out (Builds 905 to 909) they were drawn by the
  processor alone, slow with a huge clip in view. Kalibre's own window now
  does it (`kf::gpu::ViewDrawing`), the words in them drawn by the system's
  own. Found as the drawing tests came off JUCE; a test failed first. Those
  tests now hold the card to Kalibre's own drawing, and that to JUCE's
  pictures, kept.
- Build 907 on Linux and Windows: the tests made by chance drew other
  cases there, because each system's standard library turns the same
  random numbers into different picks; they now use one way of their own
  (`Tests/App/Chance.h`), the same everywhere, and their kept answers were
  recorded again. Upper and lower case differ by system, so the strings'
  and numbers' answers are kept per system. A tip with a character from
  another font (an emoji, Japanese, a tick) has JUCE's lines but its size
  is let be, as the menus' are (on the Mac with emoji, on Linux and
  Windows with ✓). On Linux, one of Kalibre's windows the system never
  said was in front counted as in front, so the X/Y Morph's corner opened
  beside an old window: now only a window the system put in front is, one
  at a time, never a hidden one (a core test, failed first). Linux's
  clipboard test asked before JUCE's copy reached the X server, and a
  plug-in apart's helper on Linux never ran JUCE's messages for the
  JUCE-hosted copy it compared with; both corrected in the tests.
- Build 908: Linux's tests didn't build (the clipboard test named JUCE's
  X window system, whose header is JUCE's own to include; now JUCE's own
  clipboard read sends its copy first). On Windows and Linux the cases
  made by chance were still drawn in another order: C++ leaves the order
  of a call's arguments (and of `+`, `*`, `|`'s two sides) to the
  compiler, and theirs work them out the other way round from the Mac's;
  each draw is now a step of its own. Lists of text kept per system
  (ignoring case is the system's own). CI's Mac, an optimised build,
  joins a sine and a cosine into one call that rounds a last bit its own
  way, so a few points of an arc differed from this Mac's: the shapes are
  kept in short (each piece's points counted and summed, bounds and fit)
  and compared within a millionth, and still to the bit against JUCE's
  while it's here. The X/Y Morph's and Multiband's window tests check the
  middle of the screen where the tests aren't the program in front (CI's
  Mac), as JUCE's windows opened then.
- The tests hold Kalibre's views in windows of Kalibre's own, not JUCE's
  carriers (`Tests/App/Held.h`: `Held`, `OnScreen`, `findIn`, `allIn`), and a
  device's window as Kalibre shows it (`testing::heldWindow`): the pictures,
  drums, drum pads, clip launcher, tools, found-in-UAT, plug-in, orchestra,
  modulator, library and plug-in-apart tests; their clicks, drags and drops
  given as Kalibre's own window gives them, their menus Kalibre's own, a
  question asked over a window of Kalibre's own (0199 layer 7, piece 8, step c).
  Then TestTrackKinds too: its three tests of plug-ins stepping aside while
  Kalibre asks something ask Kalibre's own question now, not JUCE's
  AlertWindow (each proved: with the stepping aside broken, all three fail).
  And Kalibre's own devices' windows opened as Kalibre opens them, in a window
  of Kalibre's own (`testing::openedWindow`), in TestEngine, TestFamilyDevices,
  TestContainer, TestTrackKinds and TestJuceGone; their drops and clicks
  Kalibre's own.
- Piece 8 step c: TestOwnUi's controls on Kalibre's own windows, JUCE's answers
  kept (`Tests/App/KeptUi.h`, `Tests/App/References/ui/`): the button, the
  tick box, the wheel passed on, the slider and the combo box. What a screen
  reader hears is a line from `kf::ui::heard`, each system's; a picture is
  drawn by the system's own drawing and held to JUCE's kept one as the system
  drawing's test holds it (fewer than 1 in 100 pixels far apart), as JUCE's
  drawing goes; JUCE is asked beside them only while it's fetched. Each proved:
  with one thing broken in each control, all six fail.
- Words that don't fit on one line are laid out as JUCE laid them out, on
  all three systems: over more lines at the box's full width, in a smaller
  font, before they're ever squeezed. Kalibre's own drawing had squeezed
  them first, so a long message (a JSFX's load error, say) came out on two
  cramped lines where JUCE gave three (`kf::draw::fitText`, found by the
  label's test, which failed first). The label's test joins the six, and a
  picture is now also held to JUCE's by its ground and strongest ink (within
  16 of 255), so a shade wrong everywhere, like greyed words drawn at full
  strength, is seen; the combo box and slider tests take their pictures
  with the pointer away, as JUCE's were. Then the scroll view and its bars
  (each bar's picture held on its own as well, where its thumb shows), and
  the list (its rows as a screen reader finds them, and acts on them), and
  the text box (typed into, keyed, clicked, undone, the system's typing
  through Kalibre's own `kf::ui::TextInput`); TestOwnUi's controls are all
  on Kalibre's own windows now. Then the window's mouse and drag tests:
  JUCE's side is JUCE's own components now (not Kalibre's views carried in
  JUCE's window), what they're told kept per system. Then the question
  windows: asked in Kalibre's own main window, laid out, keyed and drawn as
  JUCE's AlertWindow, its answers kept; and the system drawing test, JUCE's
  picture kept, each control's own part held to it as well; the screen
  reader's ways through a text box's words, and the settings windows (their
  sizes and pictures beside JUCE's DocumentWindow), kept. The tests' theme
  look is `testing::TheLook` (Tests/App/TheLook.h): Kalibre's own, and
  JUCE's too only while JUCE is here, so the tests draw the same once it's
  gone; TestOwnUi's converted tests build without JUCE. Every key's text and
  reading back, and Keys.json, JUCE's answers kept; then menus, the file
  panels' flags, and the rest of TestOwnUi, which now builds without JUCE
  (its tests of JUCE's carrier itself kept for JUCE only, until step e).
- Choosing a theme (View > Themes) tells every view again, so a view that
  keeps a colour of its own takes the new theme's: JUCE's look did it until
  piece 7 took it out of the app (`MainView::tellEveryView`, from a test
  that failed first).
- The view transform test the kept-answers way: Kalibre's parts alone, JUCE's
  beside them while JUCE is here, the pictures drawn by the system's own;
  then the tree, the tools, the modulators, the clipboard (what JUCE read
  back of its own copy kept), and the fonts' measuring (JUCE's numbers
  kept whole, held to a hundredth as before) and the toolbox's pointers;
  the Battle Pass's; the drawing tests (see above); a device's list of
  controls (every one of Kalibre's devices, JUCE's answers a file each,
  each device's controls started from their defaults, as the MIDI
  Production Center picks a number by chance when made), a device's
  window and the size limits and resize corner, their JUCE logs kept.
- The arrangement, the piano roll and the meters no longer include JUCE's
  drawing half (`DrawJuce.h`): with the card's drawing Kalibre's own window's
  they need only `Pen.h`. That showed the app still turning a few words and
  files into JUCE's types and straight back (the arm button's tips, the
  "Doubles it" tag, Import Audio Here, the missing files' folder, Kontakt's
  .nki, the export queue's folder name), which JUCE's header had let build:
  gone. The same for the CC lanes, notation, offline effects, plug-in
  pictures, settings window, toolbox and video views (the toolbox's names
  and help, the video's note, the pictures' folder and files), and the
  plug-in pictures and VST3 host no longer include `OwnTypesJuce.h`,
  `EditorsJuce.h` or `MessageLoop.h`: no file of the app outside the JUCE
  half step e deletes includes JUCE now.
- The drawn menus' and menu bar's tests (Windows' and Linux's menus) on
  JUCE's answers kept, with the screen they were given on: Kalibre's menu
  is shown on that screen by the test, so it answers as JUCE's did on any
  screen, and its pictures, now drawn by the system's own drawing, are held
  item by item as the other pictures are. Broken on purpose (a menu a point
  shorter, the wheel a tenth further, greyed words too strong), each fails.
- The Open and Save panels' tests (Windows' dialog, Linux's kdialog and
  zenity, the drawn panel on Linux) on JUCE's answers kept, the same on any
  computer (the folders written by name, the dates in UTC, the drawn
  panel's roots given by the test: `kf::ui::FileBrowser::rootsForTests`).
- The window tests of the Mac, Windows and Linux on JUCE's answers kept:
  the tip, what a screen reader hears, a window kept to the screen, a bare
  window's styles and hints (Windows' and Linux's recorded on CI's
  machines).
- The MIDI ports' tests without JUCE: JUCE's ports asked while it's here,
  Kalibre's otherwise held to the system's own and the ports the tests make.
- VoiceOver (and Windows' Narrator) no longer hears an empty list item for
  each of a list's spare rows past its end, as it didn't with JUCE: an empty
  Plug-ins list had read out 25 (0199 layer 7, piece 8, step c).
- The window tests and the screen reader's test on Kalibre's own window, not
  JUCE's (`TestWindow.cpp`, the first of `TestOwnUi.cpp`): its clicks and
  keys, its menus as Kalibre's own, the themes' colours as its own look draws
  them.
- The tests' main window is Kalibre's own (`Tests/App/MainHeld.h`): the
  main view in a window of Kalibre's own, as the app has it, put on no
  screen, in place of JUCE's `MainComponent`, with its picture drawn by
  the system's own canvas. The Random button, activity log, number keys,
  settings, plug-in pictures and browser, UAT, card drawing, Battle Pass
  and question tests use it (0199 layer 7, piece 8, step c begun). The
  spoilt-zips test's kept answers recorded again: its chances are drawn
  one at a time now, so its zips are others. JUCE's rescaled pictures
  kept as their own pixels, not PNGs (a PNG brought a pixel partly seen
  through back two shades off); the audio buffer's lowest kept as a value
  (-0 the same as +0, as the first test compared it).
- The picture tests on JUCE's kept answers (`Tests/App/References/pictures/`,
  a file per system): the PNGs JUCE wrote, what it read, its rescales and
  each theme's device colours. And most of the "JUCE gone" tests: the MIDI
  and audio buffers, decibels and smoothing, parameters, the resampler,
  crossover and FFT, maths, the slider's words, moments in one time zone
  (`Tests/App/OneZone.h`, moved from the streams' tests), the queue,
  rectangles, points, colours and paths (`Tests/App/References/juce-gone/`);
  the MIDI collector held to JUCE's sums on Kalibre's own types; the
  computer's details and the system's names checked by JUCE's rules once
  JUCE has gone.
- Build 909's Linux tests: the XML, tree, JSON, file stream, zlib and
  timed-wait tests keep JUCE's answers a file per system (Linux's JUCE
  answers otherwise than the Mac's there: zlib writes the system's own
  number into a gzip header, and the cases rest on each system's maths);
  a file's time checked to the second on Linux, as JUCE reads it there;
  the settings test's numbers made the same on every system.
- The tests of MIDI messages and files, the envelope, decibels and the
  no-denormals switch no longer need JUCE: JUCE's answers kept, a file
  per system.
- The device manager's and the Audio tab's tests no longer need JUCE:
  JUCE's answers kept, a file per system.
- The tests of timers, settings files and the Video tab's film no longer
  need JUCE: JUCE's answers kept (the film's a file per system). Holding
  the settings files to them found one difference: a number written with
  many decimals is now cut at 48 characters, as JUCE's was (only numbers
  as large as 10^300 reach that).
- The network tests (OSC, sockets, other programs, system libraries,
  addresses, JSON) no longer need JUCE either: JUCE's answers kept, its
  own conversations a file per system, and Kalibre's sockets and OSC also
  talking to each other.
- The tests of streams, zips, dates, files, threads, messages and timers
  no longer need JUCE (0199 layer 7, piece 8): JUCE's answers are kept in
  files, and every system checks Kalibre's against them. Nothing changes
  in Kalibre itself.

## 19 December 2026

- A tab in a line of words is as wide as JUCE made it (a space's width) on
  the Mac, Windows and Linux; the Mac had stretched it to its next tab stop.
- What the views ask of the system (menus, questions, file panels) is apart
  from JUCE's carriers (0199 layer 7, piece 6, step 11): `Uikf.h`, with no
  JUCE, and `UiJuce.h`, the tests' and tools' JUCE half.
- The theme's controls take no JUCE (0199 layer 7, piece 6, step 11):
  their own ways to set a value quietly or not, their own colours, rows
  and keys; `Theme.h` no longer includes JUCE. Nothing changes on screen.
- Copy and paste with other programs use Kalibre's own system clipboard
  (0199 layer 7, piece 6, step 11): the Mac's pasteboard, Windows'
  clipboard and Linux's selections, as JUCE used them; on Linux a program
  asking for old-style STRING text gets Latin-1, as X11 says.
- Shift-click works again where the app asks which keys are held after the
  click: Follow's Shift-click (turn the page), Random's (tracks added to
  this song) and the rack's Random (devices added to the track's) had
  acted as a plain click since Kalibre's own windows came in, because the
  app asked JUCE, which knew nothing of them (0199 layer 7, piece 6, step 11).
- Kalibre starts, runs and quits as a program of its own on each system
  (0199 layer 7, piece 7; `kf::app`, docs/framework/app.md): its message
  loop is the Mac's, Windows' or Linux's own, not JUCE's, and so are Quit
  from the Dock and the menus, songs opened from the Finder or File
  Explorer, and one Kalibre at a time (its lock now in Kalibre's own
  folder). The plug-in scanner's and a plug-in apart's helpers run on it
  too. Nothing should look different; it's in "To try on the Mac".
- The tests begin to leave JUCE (0199 layer 7, piece 8, planned in five
  steps there): they wait, post, time and sleep on Kalibre's own; JUCE's
  answers the tests compare with are kept as files on Kalibre's own
  (`Tests/App/References.h`); the tests that still use JUCE include it
  themselves (`Tests/App/JuceForTests.h`). The patches', surfaces',
  files' and network MIDI's tests use no JUCE at all; the text tests check
  Kalibre's text against JUCE's answers kept as files
  (`Tests/App/References/text/`), the way the rest will (docs/framework/
  README.md, "Proving parity" 6); the network MIDI test, built only on
  Windows and Linux, would have failed there (found and fixed first).
- The XML, tree, JSON and base 64 tests check Kalibre's against JUCE's
  answers kept as files (`Tests/App/References/xml/`), each case made from
  its own seed; JUCE's kept answers are the Mac's, which Kalibre gives on
  every system. So do the channel set's tests
  (`Tests/App/References/channels/`), the parameter attachment's, the
  screens' made-up layouts, and the shapes' and placements' (the shapes'
  kept a file per system, as they rest on each system's sines and
  cosines). The activity log's test uses Kalibre's own text, files and
  clock. The text lists' and copies' tests keep JUCE's answers too; the
  disk's roots and folder walks, this computer's own, are checked
  against the disk itself as well as against JUCE while it's here.
- Build 905 (CI at piece 7's end) failed on Linux: the Engine libraries'
  search, Linux's and Windows' own part, still used JUCE's list. Fixed;
  `tools/other_systems.py` now builds Windows' and Linux's parts of a file
  on the Mac, and found two more for Windows, in the MIDI devices test.
  On Windows it also failed on three files using `std::array` without
  including it (JUCE's headers brought it in before step 11 took them out
  of Kalibre's); `tools/std_includes.py` finds every such file, and 14
  now include what they use.
- Build 906 and 907: CI's Mac found no graphics card because Kalibre's
  Metal shaders no longer compiled: an `#include <algorithm>` had been put
  inside their text by mistake (19 December, the standard headers'
  change), so every Mac drew without Metal; this one fell back to OpenGL
  unnoticed. Taken out; Metal's compile error is now said; a core test
  checks the Mac draws by Metal (failed first); `tools/std_includes.py`
  skips raw text. The theme's look tests keep JUCE's answers (the
  colours, and the menus', tips' and fonts' a file per system).
- Build 906: the resampler's test read past the end of its 6000 samples
  (at 44.1 kHz to 1 Hz, 1.6 million asked for with no count given), and
  Windows stopped it; it now asks only for what's there, proved by the
  address checker. Build 905's 14 samples apart may have come from that.
  The Linux test of ALSA's test device uses Kalibre's own file. CI's Mac
  found no graphics card (Metal), where Build 905's did: the machine's.
- Build 905 on the Mac: Kalibre's resampler left 14 of 91,800 samples a
  last bit apart from JUCE's in CI's optimised build (its sum was folded
  into the loop, where JUCE's is a function of its own; now it is too),
  and the X/Y Morph's and the splits' plug-in windows were placed before
  they took their plug-in's size on CI's Mac (now placed from the
  plug-in's own size).
- Samples at another rate are brought to the project's by Kalibre's own
  resampler (`kf::dsp::LagrangeInterpolator`, 0199 layer 7, piece 6, step
  11): the Drum Machine's and the Clip Launcher's samples, Warp, a sound
  previewed in the browser and MP3s written at another rate. Proved the
  same as JUCE's to the last bit, so nothing sounds different.
- No more `using namespace juce` in 77 of the app's and engine's files:
  their sizes, waits, checks and messages are Kalibre's own (0199 layer 7,
  piece 6, step 11; nothing to notice). On Windows, the network MIDI
  session's announced name and Linux's network MIDI port name are
  Kalibre's own text, and so is Windows' and Linux's Kontakt drop: neither
  would have built since the changes above (found before CI).
- MIDI from keyboards, the network session and control surfaces reaches
  the engine as Kalibre's own MIDI messages, not JUCE's (0199 layer 7,
  piece 6, step 11; nothing to notice).
- The X/Y Morph's corner windows and the Multiband's and the splits' slot
  windows open beside Kalibre's window, each a step further along, as
  before Kalibre's own windows came in; they had all opened in the middle
  of the screen, one on top of the other (0199 layer 7, piece 6, step 11).
- A plug-in running apart keeps its window over Kalibre's when you click in
  Kalibre's main window, as before Kalibre's own windows came in (it could
  end up behind; 0199 layer 7, piece 6, step 11).
- What Kalibre's windows ask of the app (the clipboard, the Open and Save
  panels holding the windows back, their menus) is set up by Kalibre's own
  half, with JUCE's modal parts told apart (0199 layer 7, piece 6, step 11).
- The theme's look is Kalibre's own (0199 layer 7, piece 6, step 11): the
  menus' sizes, the questions' fonts, the tips' layout and every colour
  JUCE's colour ids gave it, each proved the same as JUCE's in every
  palette; JUCE's half of it is kept apart (`JuceLook`) for what JUCE still
  draws.

- Kalibre draws its own curves (0199 layer 7, piece 6, step 11): the rack's
  camera and eye, the library's stars, the stereo split's pie and rings, a
  tie in the notation, the toolbox's icons, the arranger's arrows, the
  menus' tick and the knobs' arcs, each the shape JUCE made, cut into the
  same lines (`kf::draw::Shape`); a font's height, a picture's place and
  the theme's fonts are Kalibre's too, and the views' drawing (`Pen`) no
  longer takes JUCE's colours, fonts or shapes. Nothing looks different:
  each is proved the same as JUCE's.

- On Windows, a second drive's name in the drawn Open and Save panel's
  list of places is its own (as "D: [Temporary Storage]"), not "Hard
  Drive": Windows was asked without the drive's backslash (Build 901).
- The drawn Open and Save panel's "file:" label is as wide as JUCE's on
  every system: a font given by JUCE's kind of height is turned into points
  from the typeface's own ascent and descent, as JUCE does, not by the
  Mac's font's 0.85 (a pixel out on Linux, Build 901).
- CI's tests corrected (Build 901), none of them a change to Kalibre: the
  pretend plug-ins one test made are forgotten before the next, so the
  scan comparison sees only real ones; JUCE's side of it asks LADSPA and
  LV2 on Linux, as Kalibre's does; the graph's kept answers are checked out
  as recorded on Windows (its git turned their line ends into CR LF); the
  main window's test looks for Kalibre's own menu bar, not JUCE's (gone in
  step 2); JUCE's Windows film is given a window (it opens only on one);
  CLAP's search counts case on Linux, as JUCE's did; JUCE's LV2 hosting in
  the tests reads the test plug-in's folder; JUCE's X window is sent to the
  server before it's read; the controls' panels are waited for by the
  clock, not by rounds (42 minutes on CI's Mac, past Windows' 3-minute
  watchdog).
- Words are measured by each system's own text (Core Text, DirectWrite,
  Pango) where JUCE's shaper measured them: the same widths to a thousandth
  of a pixel on the Mac. Bold italic in a typeface with no bold italic
  stays bold (JUCE's lost the bold when measuring).
- The toolbox's pointers and the settings windows' pictures are drawn by
  the system's own drawing, not JUCE's: the pointers the same pixel for
  pixel.
- A Lua tool's menus (Orchestration Helper's) are Kalibre's own, ticks,
  greyed items, lines and submenus as REAPER's gfx asks.
- A Lua tool's window (Orchestration Helper's) is drawn by Kalibre: each
  frame kept as a list of what to draw and drawn by the system's own
  drawing, turned to the theme's colours as before (the same colours,
  pixel for pixel, in every theme). Its rectangles and triangles are as
  JUCE drew them; its words sit up to a pixel lower, on a whole pixel, as
  Kalibre's own windows' words have since 14 December. Its words are
  measured by the system that draws them, so none is cut short.
- A JSFX's own window (Reverberator's, Transient Shuffler's, the Drawers')
  is shown by Kalibre's own view, not ysfx's JUCE one: the same picture
  pixel for pixel, the same keys, pointer and buttons, its menus Kalibre's
  own. A menu asked for just as its window closes no longer waits forever.
- A Lua tool's keys and the keys held are told it in Kalibre's own words,
  not JUCE's (nothing changes for it).
- On Linux, words are laid out with each letter where the typeface puts
  it, not rounded to a whole pixel (Pango's way since 1.44; JUCE never
  rounded): a line measured up to 12 pixels from JUCE's (Build 902).
- On Windows, words in italic are in the typeface's own italic (Verdana
  Italic), as JUCE's, not Verdana slanted by Windows; a character Verdana
  lacks (a note sign) is drawn from the font Windows falls back to as
  JUCE drew it, not thickened in bold, and the line's height above and
  below counts that font, as JUCE's does (Build 902).
- CI's tests corrected (Build 902), none of them a change to Kalibre: a
  bare window's hints compared with JUCE's rule where Linux's test screen
  has no window manager to make JUCE write them; the test LV2's change
  made later on its own thread compared in the block after, where JUCE's
  and Kalibre's land either side by chance; the controls' panels looked at
  again, waiting longer, when CI's busy Mac caught one before its look at
  the parameters; Windows' film's volume not compared with JUCE's, which
  reads a silent film's volume from memory left over (185262).
- The Drum Machine's Drag to Timeline works again: since its window became
  Kalibre's own (18 December) the drag looked for JUCE's and never began;
  now it's Kalibre's own drag, the button's picture see-through under the
  pointer, as before.
- On Linux words are measured as JUCE measured them, to a 65,536th of a
  point (HarfBuzz itself, in the font Pango chose): no box a pixel wider or
  narrower than it was. On Windows words are drawn as JUCE drew them, not
  snapped to the pixel grid nor darkened. A question's lines are as tall as
  JUCE's fonts (its window was a pixel short on Linux).
- Kalibre asks each system itself about the screens, the pointer and
  whether it's in front (where windows first open, menus and the toolbox
  kept on the screen), as JUCE did: the same answers.
- KalibreRender opens the devices' panels in the rack on the Mac too (they
  waited for a window on the screen, which the renderer's never is).

## 18 December 2026

- JUCE's clip for plug-ins in the rack is gone (Kalibre's own window does
  its work now), and so is the JUCE half of the watch for sideways swipes
  over the rack; nothing to see. A plug-in's window and a plug-in apart's
  helper hold only Kalibre's own panels now: JUCE's editor, which only
  the tests used, is the tests' to hold.
- The plug-ins' pictures in the browser are Kalibre's own now: taken,
  kept and read without JUCE, made smaller by Kalibre's own scaling
  (the same size, a shade or so softer or sharper than before at most).
- The Lua tools' letters are cut from a picture of Kalibre's own (the same
  letters as before).
- Linux's LADSPA test built again (two pictures of different kinds in one
  line, Build 899).
- Two tests made to say more or wait for CI's slower Mac (Build 898): the
  plug-in scan comparison prints what differs; the controls' panels wait
  past JUCE's 100 ms refresh before they're read.
- On Windows the Video tab's picture is Kalibre's own now (Media
  Foundation), not JUCE's DirectShow one: it should look and follow the
  song as before.
- Build 898 found Windows and Linux not building: the VST3 host's file
  watch on Linux (now through Kalibre's message-loop file,
  `watchFile`, JUCE's loop's until piece 7), a name used twice on Windows,
  `iswspace`'s header, the file browser's up button, and two tests not yet
  on Kalibre's own MIDI buffer and the rack's views (API moves).
- A plug-in's own window in the rack is shrunk to fit and cut at the rack's
  edge by Kalibre's own window now, not JUCE's clip: on the Mac drawn
  smaller and clicked where it shows, as before; on Windows and Linux cut to
  the part that shows. A plug-in kept apart is told the same, and its
  helper's window is a window of Kalibre's own now, not JUCE's. Nothing
  should look different.

- Kalibre's own views can be drawn shrunk and moved, as JUCE's could (a
  view's transform), proved against JUCE's: for the rack to fit Kalibre's
  own devices without JUCE. And a point exactly half way across a view's
  edge now finds what JUCE found there (it found the view behind).

- When a device has no window of its own (a plug-in without one, or any device shown as a list of its controls), the list is drawn by Kalibre's own tree and controls now, not JUCE's: the same rows, controls and places, a plug-in's groups opening and closing with the same small triangles, the same keys. The words in it are a little larger than before, until the step that draws text as JUCE did. For whoever works on Kalibre: `kf::ui::TreeView` (JUCE's `TreeView` ported, [tree-view.md](framework/tree-view.md)) is held to JUCE's over 130 steps of clicks, keys and changes, and the list to JUCE's for every one of Kalibre's 34 devices; the resize corner now rounds a drag as JUCE's does (it cut a fraction short, caught by its new test before anyone used it).

- For whoever works on Kalibre: every device's window (Kalibre Synth's, Sampler's, the Drums', a plug-in's own, and the rest) is a view of Kalibre's own now, not a JUCE part; its size limits and the striped corner to resize it by are Kalibre's own, held to JUCE's by tests. Nothing should look or behave differently. Found on the way and fixed: a device with no window of its own showed an empty list of controls where JUCE still holds it (the rack's).

- For whoever works on Kalibre: JUCE's Open and Save panels are gone from Kalibre. `KALIBRE_JUCE_FILE_PANELS=on` no longer brings back JUCE's; on Linux with neither kdialog nor zenity installed, the Open or Save panel Kalibre shows is its own drawn one, `kf::ui::FileBrowser`, JUCE's drawn browser ported and checked against it step by step: the same rows in the same order, the same places, typing a path, going up, Ctrl+H for hidden files, New Folder and the question before writing over a file. Its file sizes and dates are now readable on the dark panel, and its window can be moved. The Mac, Windows and Linux with kdialog or zenity were already showing the system's own panel.

- For whoever works on Kalibre: JUCE's menus are gone from Kalibre. `KALIBRE_JUCE_MENUS=on` and `KALIBRE_OWN_MENUS=off` no longer bring back JUCE's pop-up menus; on Windows and Linux the menu bar along the top of the main window (File, Edit, Track…) is Kalibre's own now, `kf::ui::MenuBar`, JUCE's ported rule for rule and checked against it: each name's place, the bar drawn the same to the pixel, a menu opening under its name, Left and Right, the pointer moving to another name, a click off the names closing it. Nothing looks different; on the Mac the menu bar was already the Mac's own.

- For whoever works on Kalibre: JUCE's windows are gone from Kalibre. `KALIBRE_JUCE_WINDOWS=on` no longer brings back JUCE's main window, settings windows, plug-in windows, toolbox or Battle Pass window: every window is Kalibre's own, as it has been by default since 14 December. On Linux the app now needs X11's, Cairo's and Pango's headers to build. The tests that compare a window with JUCE's make JUCE's themselves (0199 layer 7, piece 6, step 1). Nothing on screen changes.

- For whoever works on Kalibre: no part of Kalibre includes JUCE's plug-in module any more; JUCE's plug-in description conversions live with the tests. The LV2 standard's own descriptions, which Kalibre's LV2 hosting gives to every LV2 plug-in's world, are built in from Kalibre's own copy of LV2 (`Source/Engine/Lv2Bundles.h`, written by `tools/lv2_bundles.py`) in place of JUCE's, the same to the byte (0199 layer 7, piece 5c, step 9). Nothing changes in the sound or on screen.

- For whoever works on Kalibre: Kalibre's ARA (Melodyne and other plug-ins that read the track's audio themselves) keeps its document with its own code, `kal::ara` (`Source/Engine/AraModel.h`), in place of JUCE's, ported from it and held to it call for call by a test. Kalibre no longer needs JUCE for ARA; the tests that compare with JUCE's hosting start JUCE's plug-ins' ARA themselves. JUCE's version crashed if a plug-in's renderer was let go while still holding two or more clips; Kalibre never did that, and its copy doesn't crash there (0199 layer 7, piece 5c, step 8). Nothing changes in the sound or on screen.

- For whoever works on Kalibre: Kalibre itself no longer carries JUCE's way of hosting plug-ins for the tests to compare with. The test program keeps it (JUCE's player in a plug-in's helper, its window, JUCE's plug-in windows), and Kalibre only knows whether it's there. Kalibre's render tool finds the Orchestration Helper's window again (it had looked for JUCE's kind since 17 December) (0199 layer 7, piece 5c, step 7). Nothing on screen or in the sound changes.

## 17 December 2026

- For whoever works on Kalibre: Kalibre's own VST3, Audio Unit and CLAP hosting has no JUCE in it now but the VST3 window's frame: they describe plug-ins in Kalibre's own words, and the VST3 host pauses the window's thread with Kalibre's own lock, JUCE's way step for step. What songs and the plug-in list keep (an Audio Unit's name for itself, a CLAP's number) is made exactly as before, so nothing saved changes (0199 layer 7, piece 5c, step 6).
- For whoever works on Kalibre: nothing in the app sees a device through JUCE any more. A device with no window of its own shows Kalibre's own list of its controls, the same as JUCE's (checked control by control on all 34 of Kalibre's own devices); JUCE's view of a device is kept only in the tests until they move off JUCE (0199 layer 7, piece 5c, step 5, part 4d). Nothing on screen or in the sound changes.

- For whoever works on Kalibre: Kalibre's own channel set (`kf::audio::ChannelSet`, which speakers a plug-in's channels are for, and the Mac's speaker layouts), ported from JUCE's and compared with it answer for answer; the Audio Unit and VST3 hosts use it. A plug-in apart's helper plays Kalibre's own device rather than JUCE's view of it (0199 layer 7, piece 5c, step 5, parts 4b and 4c). Nothing on screen or in the sound changes.

- For whoever works on Kalibre: the engine hands out its devices only as Kalibre's own (0199 layer 7, piece 5c, step 5, part 4a): JUCE's view of a device is gone from the app's lookups, a JSFX's print to the song, a Lua tool's block and the helpers that look inside them. Nothing on screen or in the sound changes.

- For whoever works on Kalibre: a device prepared to play no longer takes the sample rate from that (0199 layer 7, piece 5c), as JUCE's processor didn't: the graph sets it first, so an LV2 plug-in's window is told the rate JUCE's hosting told it. A plug-in apart's helper asks the device, not JUCE's view of it, whether it has a window, which the device windows of Kalibre's own had broken before they were committed. Found by the tests, each with a test that failed first.

- For whoever works on Kalibre: ARA (Melodyne and other plug-ins that edit audio in place) starts from the device itself (0199 layer 7, piece 5c, step 5, part 3): a plug-in Kalibre hosts joins through its own ARA support, not JUCE's view of it. The ARA tests, which compare it with JUCE's hosting to the sample, go through the new way. Nothing the musician sees changes.

- For whoever works on Kalibre: every device's window is Kalibre's own (0199 layer 7, piece 5c, step 5, part 2): `kal::DevicePanel`, ported from JUCE's `AudioProcessorEditor` and proved to resize as it does (limits, the side dragged, its corner, the host's scale, the window told), with one open at a time as JUCE's rule. The 20 kinds of built-in panel, a hosted plug-in's view, a plug-in apart's and the generic one are panels; the rack, plug-in windows, the offline effects, the containers and the drum machines hold them, and the plug-in hosts close a plug-in's window through its device. Nothing the musician sees changes.

- For whoever works on Kalibre: the sound inside Kalibre is in Kalibre's own buffers (0199 layer 7, piece 5c, step 5, part 1): audio files read and written, the sample editor and audio editing, previews, Orchestra, the MP3 writer, the devices' workings (Kalibre Drums, Drum Pads, Morph, Split, the Lua tools, the clip launcher, the hardware insert), network MIDI and the sync devices (`kf::audio::Buffer`, `kf::midi::Buffer`, which takes a whole MIDI message as JUCE's did, from a test that failed first). Nothing the musician hears changes.

- For whoever works on Kalibre: the audio graph is no longer JUCE's (0199 layer 7, piece 5c, step 4, part 4): it holds Kalibre's own devices, its ends, ids and connections are Kalibre's (by JUCE's rules), the plug-in wrapper (`TimedPlugin`) and the mixer's parts are Kalibre's own processors, the engine is Kalibre's own play head, and JUCE's player is gone from the engine. What JUCE's graph played and said was kept first (`Tests/App/References/graph/`), and the graph tests compare Kalibre's with it

- For whoever works on Kalibre: the built-in devices' panels tie their knobs and buttons to the device's own controls through Kalibre's own attachment (`kf::audio::ParameterAttachment`, proved against JUCE's), and the rack, the plug-in windows, the Container, Split, X/Y Morph, Drum Machine, Drum Pads, offline effects and plug-in pictures open and find a device's window from the device (`DeviceInstance::hasEditor`, `getActiveEditor`, `editors::open (DeviceInstance&)`); the window itself is still JUCE's until step 5 (0199 layer 7, piece 5c, step 4, part 3)

- For whoever works on Kalibre: automation, modulators, MIDI learn, Load Again's settings, Random Settings, the AI agents' parameter tools, the ReaScript functions, the modulator target menu and the plug-in report's list of controls read and move each device's own controls (`kf::audio::Parameter`), not JUCE's stand-ins for them; the same values, set the same way (0199 layer 7, piece 5c, step 4, part 3)

- For whoever works on Kalibre: every device is now made and owned as Kalibre's own (`kal::DeviceInstance`): the plug-in manager, every format (Audio Units, VST3, CLAP, LV2, LADSPA), the plug-in apart's stand-in and every built-in device give one, and the Container, X/Y Morph, the splits, Kalibre Drums, Drum Pads, Offline Effects, plug-in pictures and the graph's node for each device hold it, playing it straight on Kalibre's own buffers where they're Kalibre's; JUCE's view of a device is one it lends for what's still JUCE's (the graph and the windows). JUCE's hosting is only for the tests to compare with, which ask it themselves (0199 layer 7, piece 5c, step 4, part 3)

## 16 December 2026

- For whoever works on Kalibre: the plug-ins the tests load (Kalibre Test Plugin as a VST3, an Audio Unit and an LV2, and Kalibre ARA Test Plugin) are written on each format's own interface, not made by JUCE: every answer a host gets and every sample they play are the same as JUCE's made ones, line for line, and each is about a fiftieth of the size (stage 6, 0199 layer 7, piece 4)
- For whoever works on Kalibre: CI's Build 894 found two things in those test plug-ins: their version said "0.0.0" where JUCE's made ones say the build's ("894.0.0"), and on Linux the VST3s ran their jobs on a thread of their own where JUCE's run them on the host's (given its run loop), so a test crashed; both now as JUCE's, and the tests' little host gives its run loop on Linux too; then Build 895 found three more on Linux (the VST3 didn't load, the LV2's window at a new scale, its message a block early), each now as JUCE's, and then Build 896's crash on Linux when a host let go of the test plug-in (0199 layer 7, piece 4)
- For whoever works on Kalibre: MIDI messages, MIDI files, the built-in instruments' envelope, the no-denormals switch, decibels and adding one block to another are Kalibre's own, each the same as JUCE's to the byte or the sample; MIDI import and export, the browser's preview and scan, the built-in instruments, the drum devices and the VST3 and CLAP hosting use them (stage 6, 0199 layer 7, piece 5a)
- For whoever works on Kalibre: Kalibre's own device manager, which chooses the sound card, its rate and buffer size and keeps the choice in Audio.xml, made from JUCE's rules and proved the same on made-up cards; the engine moves onto it next (stage 6, 0199 layer 7, piece 5b)
- The sound card you choose on the Audio tab (and its channels, sample rate and buffer size) is remembered: Kalibre opens it again next time. Until now it was forgotten at every launch, and Kalibre started on the system's default
- The Audio tab is Kalibre's own, laid out and working as before: Output with Test, Input with its level meter, the channels in pairs, Sample Rate, Audio Buffer Size and Active MIDI Inputs, where unticking a keyboard stops Kalibre listening to it until you quit; on the Mac, Bluetooth MIDI opens the Mac's own window for pairing a Bluetooth keyboard. The MIDI Output box is gone: nothing in Kalibre played to it (tracks and sync each choose their own output)
- For whoever works on Kalibre: one device type of Kalibre's own, `kal::DeviceInstance`, around every device (its sets of channels by JUCE's rules, its listeners, bypass, suspension, programs and state), proved against JUCE's processor; JUCE's view of a device (OwnProcessor) now holds one
- For whoever works on Kalibre: a plug-in played apart (in its own helper) is now held as every plug-in Kalibre hosts itself, its stand-in one of Kalibre's own plug-ins, not JUCE's kind; and HostedProcessor (Instant Virtual Instrument's original as a device) lives with the tests, the only place that used it
- For whoever works on Kalibre: a timer started while Kalibre's timer thread was held back (a busy machine) no longer comes early; JUCE's did, and so did Kalibre's copy of it (Build 897, CI's Mac)
- For whoever works on Kalibre: the plug-in manager finds, describes and opens plug-ins through Kalibre's own formats (Audio Units, VST3, LADSPA, LV2, CLAP), JUCE's format manager and its CLAP format gone; `KALIBRE_JUCE_SCAN` and `KALIBRE_JUCE_HOSTING` no longer bring JUCE's scan or hosting back (0199 layer 7, piece 5c)
- For whoever works on Kalibre: `KALIBRE_JUCE_GRAPH`, `KALIBRE_OWN_GRAPH` and `KALIBRE_JUCE_AUDIO_FILES` no longer bring JUCE's graph or JUCE's sound file readers back: Kalibre's own are the only ones (0199 layer 7, piece 5c)
- For whoever works on Kalibre: the track input menu's and the Studio panel's MIDI port lists, and every MIDI output Kalibre opens, are Kalibre's own, JUCE's gone; the lists compared with JUCE's, name, identifier and order (0199 layer 7, piece 5b)
- For whoever works on Kalibre: the engine, the sound previews and the Audio tab play through Kalibre's own device manager, JUCE's gone and `KALIBRE_JUCE_DEVICES` with it; the Audio tab compared with JUCE's chooser on made-up cards, every line the same in 15 steps (0199 layer 7, piece 5b)
- About Kalibre says Kalibre's licence (the GNU Affero General Public License, version 3) and where its source is, and its new Licences… button opens Licences.txt: every library Kalibre is built with and its licence in full, which now goes with Kalibre on every system (stage 6, 0199 layer 7, piece 3)
- For whoever works on Kalibre: the test of the Audio tab's chooser (the UAT's fix) shows the browser first, as the musician had it; on its own it found the browser hidden and failed
- For whoever works on Kalibre: Kalibre.app, Kalibre.exe and Kalibre are made by Kalibre's own build, not JUCE's app maker: the same Info.plist key for key, the same icon, songs opened by a double-click as before; Windows' icon and version written in as JUCE did (stage 6, 0199 layer 7, piece 2)
- For whoever works on Kalibre: the code asks `KF_MAC`, `KF_WINDOWS` and `KF_LINUX` (Kalibre's own, `BuiltFor.h`) which system it's built for, not JUCE's names; the same answers (stage 6, 0199 layer 7, piece 2)
- For whoever works on Kalibre: FLAC, Ogg, Vorbis, Opus, zlib, the VST3 SDK and LV2's libraries are kept in Kalibre's own `ThirdParty` folder, the same files JUCE's download carried, so the build no longer reaches into JUCE's for them (stage 6, 0199 layer 7, piece 1)
- Plug-ins' panels in the rack are drawn again in Kalibre's own window; every one was blank, then black (the plug-in never attached to its view) (the UAT, Build 892)
- Kalibre no longer crashes as it quits with a CLAP plug-in (Pro-Q 4) in the song: a CLAP's file stays loaded until Kalibre ends, as a VST3's does (the UAT, Build 892)
- The browser's Audio tab is drawn under its buttons in Kalibre's own window, not over them: a JUCE part placed or hidden by its own calls is put there (the UAT, Build 892)
- Tips go when the pointer is over another window, a Save panel or a plug-in's own view, not only when it leaves Kalibre's window (the UAT, Build 892)
- On the Mac, a menu of the menu bar whose words change while it's open (Automate Cutoff, after an agent moved a control) shows the new words, not an empty box (the UAT, Build 892)
- For whoever works on Kalibre: the chat backup tool (`tools/export-chat.py`) can start a part at a time of day, not only a day
- Command-W closes Battle Pass after a click in the game too; Command keys go to the window unless something in the game is being typed in (the UAT, Build 892)
- The app's and tools' text and files are Kalibre's own (`kf::String`, `kf::File`), every name, number, date and path as before; the library scan walks the sample folders with Kalibre's own walk, links and loops of links as JUCE's, and its index unchanged; Final Cut XML is read by Kalibre's own XML; what's left of JUCE's is where a JUCE part still takes or gives it (stage 6, 0199 layer 6)
- The Plug-in Manager's right-click is headed "File Riffer As" again, not "juce::File Riffer As" (since Build 884)
- Windows builds again: a film is handed to Windows' video player as a file it reads (Build 891 stopped there)

## 15 December 2026

- On the Mac, the menu bar has File, Edit, Track and the rest again: JUCE, finishing its start after Kalibre's, put up its own bar with only the Kalibre menu in place of Kalibre's (Build 890, 0199 layer 2)
- Transient Shuffler plays its 8 voices with its window open (it played one once its window had drawn, none with Align Phase off) and drawing can't lengthen its samples by one: its voice count and its window's new values were one name to JSFX (Build 887)
- The engine's text and files are Kalibre's own (`kf::String`, `kf::File`, lists of text sorted and searched as JUCE's), every name, number and path as before (stage 6, 0199 layer 6)
- From Build 884: Windows builds again (a name used twice in its drawing, the video's place, a number type); on Linux a socket shut while waited on answers as JUCE's, an LV2 window is told its size as JUCE's tells it, and a drawn menu opened from a JUCE part chooses the item a drag is let go on (0199 layers 5 and 6)
- Kalibre's own timers, change messages and settings file (Kalibre.settings, written as JUCE wrote it; older ones load), and on the Mac the Video tab's film is Kalibre's own (AVFoundation, as JUCE's); Windows keeps JUCE's film for now (stage 6, 0199 layer 6)
- Kalibre's own network, OSC and other programs: agents' MCP connection, OSC control surfaces, network MIDI, opening a page or file, running another program and loading a plug-in's library are Kalibre's own code, each against JUCE's; a write to a connection that's gone no longer ends Kalibre (stage 6, 0199 layer 6)
- Zip files (File > Archive, DAWproject, MusicXML's .mxl), the patches' squeezed files and everything a plug-in apart sends its helper are read and written by Kalibre's own streams and its own copy of zlib, JUCE's to the byte (stage 6, 0199 layer 6)
- Kalibre's own views (the arrangement, the piano roll, the rack, the mixer, the browser, the library, the toolbox and the rest) hold Kalibre's own rectangles, points, lines, colours, shapes and strokes rather than JUCE's, each with JUCE's sums; every picture as before, to the pixel (stage 6, 0199 layer 5)
- On Windows and Linux the Open and Save panels are made by Kalibre itself, set as JUCE's set them: Windows' own dialog, and on Linux the desktop's (zenity or kdialog); `KALIBRE_JUCE_FILE_PANELS=on` brings JUCE's back (stage 6, 0199 layer 5)
- On Windows and Linux every menu is drawn by Kalibre itself, as JUCE's were: where it opens, its size, a choice box's list, the keys, submenus, clicks and drags; `KALIBRE_JUCE_MENUS=on` brings JUCE's back (stage 6, 0199 layer 5)
- On the Mac a choice box's list is the Mac's own menu, as a pop-up button's: over the box with the chosen item (or the first) where the box is, at least as wide, the keys the Mac's; `KALIBRE_JUCE_MENUS=on` brings JUCE's list back (stage 6, 0199 layer 5)
- Each plug-in manager has LV2 plug-ins of its own, as JUCE's: a bundle loaded once is no longer listed by a later scan that wouldn't find it, and `LV2_PATH` is read again each time (0199 layer 4)
- Windows builds again: Kalibre's own font measuring named two things the same (0199 layer 6)

## 14 December 2026

- On Linux, LV2 plug-ins are found and described by Kalibre's own scan, every field as JUCE's; `KALIBRE_JUCE_SCAN=on` brings JUCE's back (0199 layer 4)
- On Linux, LV2 plug-ins are opened and played by Kalibre's own hosting, JUCE's to the sample (sound, MIDI, latency, sidechains, knobs, programs, saved state either way, apart); no window yet with it; `KALIBRE_JUCE_HOSTING=lv2` brings JUCE's back (0199 layer 4)
- LV2 plug-ins' own windows shown by Kalibre's own hosting, as JUCE's (sized, resized both ways, knobs both ways, made again with the plug-in); what the plug-in tells its window passes the audio thread without waiting (0199 layer 4)
- Windows builds again: a framework file's name (`WeakReference.h`) hid one of Windows' own; it's `Weak.h` now (0199 layer 6)
- On Linux, LADSPA plug-ins are found, opened and played by Kalibre's own code, the same as JUCE's to the sample; `KALIBRE_JUCE_HOSTING=on` (or `=ladspa`) brings JUCE's back (0199 layer 4)
- Kalibre's own sound graph now plays every song by default; `KALIBRE_JUCE_GRAPH=on` brings JUCE's back (stage 6, 0199 layer 2)
- On Windows and Linux, Kalibre's own sound and MIDI devices are now the default, as on the Mac; `KALIBRE_JUCE_DEVICES=on` brings JUCE's back (0199 layer 2)
- Kalibre's own graph plays the tracks' own parts (their source, fader, sends, the metronome) straight on Kalibre's own buffers, no JUCE between (0199 layer 3)
- Plug-ins hosted by Kalibre itself play straight on Kalibre's own buffers, with Match Loudness, recording what a plug-in plays and automation on them too (0199 layer 3)
- Kalibre's own player takes the sound card's blocks into the graph, and live MIDI from a keyboard into the next block, as JUCE's did to the sample but with no lock (`OwnPlayer`, `kf::midi::Collector`; 0199 layer 3)
- Layer 6 of JUCE gone (the basics: text, files, time, maths) planned in seven pieces (0199)
- Kalibre's own small sums (largest, limit, rounding, pi, random numbers) in place of JUCE's, the same answers to the bit, used throughout (about 1,000 places; 0199 layer 6)
- Fixed: a whole-number slider of Kalibre's own showed an exact half rounded up (2.5 as 3), where JUCE's showed 2
- Kalibre's own clock and dates (`kf::time`, `kf::Time`) and computer details (`kf::system`), giving JUCE's readings and words, used throughout in place of JUCE's (0199 layer 6)
- Fixed: a second configure of the build applied Kalibre's JSFX drop fix again, and the build stopped (only on a computer that had built before, never on CI)
- Fixed (Build 880, Windows): Kalibre's own VST3 scan named a plug-in's folder where JUCE's names the program file inside it, when it has to load the plug-in to describe it
- Fixed (Build 880, Windows): Kalibre's ScaleView drew its note names in Verdana; the original's are in Windows' own Segoe UI. Kalibre's fonts can now name a typeface on every system
- Kalibre's own locks, spin lock and lock-free queue (`kf::CriticalSection`, `kf::SpinLock`, `kf::ScopedLock`, `kf::AbstractFifo`), made as JUCE's and used throughout; the library scanner, the agents' server and background reads on Kalibre's own threads (0199 layer 6)
- Kalibre's own real-time threads, thread pool and weak reference, each proved beside JUCE's: the graph's audio workers, sound previews, warped audio and CLAP's messages use them; no JUCE thread is left (0199 layer 6)
- Instant Virtual Instrument's keyboard plays from the computer's letter keys again (A W S E D F T G…), as the original's: Kalibre's own windows now say when a key is let go (0199 layer 4)
- The ARA test plug-in applies its Edit knob only when it's moved, so a reopened song keeps its edit: "ARA apart" no longer fails now and then
- KalibreBench reads a program's memory from the system, as `ps` does, without starting `ps`
- The new Instant Virtual Instrument processor test judges a near-silent block against the loudest played yet, off the Mac (the two copies differ there by a hundred-thousandth of full scale; the Mac still matches to the bit)
- Fixed: a window of Kalibre's own (a question's, as it closed) could crash Kalibre when the pointer entered it just as it went
- Fixed: Build 879 didn't build on Windows and Linux (an Audio Unit setting changed on the Mac only)
- KalibreBench no longer waits for ever on the Mac's own Edit menu (it closes it once it's open), and CI's benchmark steps have a time limit (stage 6, 0199)
- VST3 plug-ins and Audio Units now open with Kalibre's own hosting by default; `KALIBRE_JUCE_HOSTING=on` brings JUCE's back. Apple's own Audio Units sound, save and show their knobs exactly as before (stage 6, 0199 layer 4)
- Melodyne and other ARA plug-ins now work through Kalibre's own VST3 and Audio Unit hosting too, in Kalibre and in a plug-in's helper, sounding and keeping their edits exactly as before (stage 6, 0199 layer 4)
- An Audio Unit that changes its latency while it plays is now heard at once by Kalibre's own hosting; in a plug-in's helper (plug-ins apart) it took a second to arrive (stage 6, 0199 layer 4)
- A sample dropped on one of Transient Shuffler's rows now always goes into that row; before, now and then it went into the other one, as the device's drawing could take the file before it had seen where the pointer was (found by its test, which failed now and then)
- Instant Virtual Instrument is now Kalibre's own copy, built without JUCE: the same sound, settings, words and window, laid out the same at every size and Text Size; its Text Size is kept in Kalibre's own folder, its window is resized by its edges, and its keyboard can't yet be played from the computer's letter keys (stage 6, 0199 layer 4)
- ScaleView is now Kalibre's own copy, built without JUCE: it shows, saves and passes sound and MIDI on as before; its menus are the Mac's own, as Kalibre's other menus (stage 6, 0199 layer 4)
- A plug-in's own window (CLAP always; VST3 and Audio Unit in Kalibre's own hosting) now draws straight into Kalibre's window, in a view the system itself provides, with nothing of JUCE's in between (stage 6, 0199 layer 4)
- A CLAP plug-in's window made smaller than the plug-in allows now stays as small as it can be, as a VST3's does, instead of cutting the plug-in off; a CLAP whose window can't be opened shows its knobs instead of a line of words
- A CLAP plug-in turning one of its own knobs within a single block (as when it follows a MIDI controller) is now heard as a whole move, its start included; before, only its end reached Kalibre (found by the new CLAP tests)
- CLAP plug-ins are hosted as Kalibre's own kind of device, as VST3s and Audio Units in Kalibre's own hosting; they sound, save and show as before (stage 6, 0199 layer 4)
- Kalibre's own VST3 and Audio Unit hosting gives Kalibre's own kind of device, held for the mixer's graph as the built-in devices are; it plays, saves and shows its window as before (stage 6, 0199 layer 4; still off by default)
- A VST3 plug-in's right-click menu is shown by Kalibre, as before with JUCE's hosting, when Kalibre's own hosting is on (stage 6, 0199 layer 4)
- VST3s and Audio Units are found and described by Kalibre's own scans, as before; `KALIBRE_JUCE_SCAN=on` for JUCE's (stage 6, 0199 layer 4)
- Kalibre's own plug-in description and plug-in list, reading and writing the list of scanned plug-ins as before (stage 6, 0199 layer 4)
- The plug-in manager keeps its list in Kalibre's own; the browser, Plug-in Manager and menus read it (stage 6, 0199 layer 4)
- Kalibre's own devices can have further outputs and a sidechain input, as plug-ins do (stage 6, 0199 layer 3)
- The Multiband, Container and Stereo Split split sound with Kalibre's own crossover filter and FFT (stage 6, 0199 layer 3; the same sound to the last bit)
- Every track's own playing and recording part runs on Kalibre's own device base (stage 6, 0199 layer 3; it plays, records and automates as before, no slower)
- The family's ReaImGui and gfx tools run on Kalibre's own device base (stage 6, 0199 layer 3; they look, play and save as before)
- The Hardware Insert runs on Kalibre's own device base (stage 6, 0199 layer 3; it looks, plays and saves as before, and still plays on its own)
- The tests' arpeggiator and sloppy library run on Kalibre's own device base (stage 6, 0199 layer 3)
- XY Morph runs on Kalibre's own device base (stage 6, 0199 layer 3; it looks, plays and saves as before)
- The Container runs on Kalibre's own device base (stage 6, 0199 layer 3; it looks, sounds and saves as before)
- The Multiband and Stereo Split run on Kalibre's own device base (stage 6, 0199 layer 3; they look, sound and save as before); the guide's pictures find the devices moved today again
- Kalibre Synth, Kalibre Sampler and Trombolese run on Kalibre's own device base (stage 6, 0199 layer 3; they look, sound and save as before)
- The Clip Launcher runs on Kalibre's own device base (stage 6, 0199 layer 3; it works as before)
- Drum Pads runs on Kalibre's own device base (stage 6, 0199 layer 3; it works as before)
- Kalibre Drums runs on Kalibre's own device base (stage 6, 0199 layer 3; it works as before)
- The family's JSFX devices run on Kalibre's own device base (stage 6, 0199 layer 3; they work as before)
- Linux: a question with a box to type in (Rename and the like) gives the box the keys at once, its words chosen, so typing replaces them
- The Note Splitter runs on Kalibre's own device base (stage 6, 0199 layer 3; it works as before)
- Kalibre's own knobs, switches and choices for its devices, the same as JUCE's to the last value and word (stage 6, 0199 layer 3; nothing you'll see yet)
- Every track's fader, every send's level and the metronome are Kalibre's own processors now (stage 6, 0199 layer 3); they sound exactly as before, to the last bit
- CI builds fixed: Windows and Linux build again (a Mac-only window setting, and a name clash on Linux); the Mac's app tests no longer crash (Kalibre's own audio buffer wrote past its memory when resized a certain way); settings windows and Battle Pass kept to a small screen as JUCE's were
- An FX track's gate and blend, and a switched-off plug-in's stand-in delay, are Kalibre's own processors now (stage 6, 0199 layer 3); they sound exactly as before
- Kalibre's own audio buffer, the same as JUCE's to the last bit, ready for Kalibre's own processors (stage 6, 0199 layer 3; nothing you'll hear yet)
- Kalibre's own MIDI buffer, the same as JUCE's byte for byte, ready for Kalibre's own processors (stage 6, 0199 layer 3; nothing you'll hear yet)
- Linux: the toolbox closed at once no longer ends Kalibre (its window asked for the keys after it had gone)
- On the Mac the Open and Save panels are made by Kalibre itself, set as before (stage 6, 0199 layer 5); a combo box's list keeps its look, now as wide as the box in every window
- A question (a name, a tempo) is asked in a window of Kalibre's own, no longer JUCE's (stage 6, 0199 layer 5): it looks and sits as before; a click on the main window meanwhile brings it forward
- On the Mac every menu Kalibre opens, and the menu bar, is the Mac's own by default (stage 6, 0199 layer 2): drawn by the Mac, with Kalibre's keys written beside the menu bar's items
- On the Mac, Kalibre plays and hears MIDI through its own CoreAudio and CoreMIDI by default (stage 6, 0199 layer 2): the same devices by the same names; Settings shows them as "CoreAudio (Kalibre)"
- Kalibre's own windows open at the size asked on a small screen, as JUCE's did: DAW Battle Pass and the settings windows were shrunk to fit it, and on Windows a settings window couldn't be made smaller than its smallest by Kalibre itself (0197 layer 7, found by CI)
- The toolbox opens in a small window of Kalibre's own (0197 layer 7): as before, over the window, Esc or a click elsewhere closes it
- Kalibre's main window is Kalibre's own now, not JUCE's (0197 layer 7): it looks and works as before, the browser, the rack and the arrangement in it; a question ("Save the changes?", a name to type) shows in a small window over it, under the top bar as before; the settings windows open in the middle of it
- In the settings windows (File > Studio..., Help > Keys..., the Plug-in Manager and the others), a menu opens under the button that shows it, not at the pointer; a click on one while the toolbox or a question is open goes to that first, as before they were Kalibre's own; moving the mouse there counts for the top bar's Making Music timer (0197 layer 7)
- The main window's frame, which holds the top bar, the arrangement, the lower zone, the browser and the transport, is Kalibre's own view now (0197 layer 2): it looks and works as before (the divider and the browser's edge dragged, clicked and double-clicked, every key, the title saying Edited); every view Kalibre draws is now its own, leaving JUCE's windows around them for layer 7
- The toolbox (Control-right-click over the arrangement or the piano roll) is Kalibre's own view now (0197 layer 2): it looks and works as before; the Split tool's scissors no longer have a stray line across them, drawn since its drawing became Kalibre's own
- The device rack, each plug-in's panel and the modulators beside them are Kalibre's own views now, not JUCE's (0197 layer 2): they look and work as before, sounds dropped on a sampler's or Drum Pads' window in the rack included; a plug-in's own window stays JUCE's until stage 6
- A plug-in moved out of the rack into its own window (⧉) steps aside again while Kalibre asks a question, so it can't cover "Save the changes?" (it hadn't since its window became Kalibre's own the day before)
- Linux: a window of Kalibre's own says it's shown as soon as it's asked to be, as JUCE's did, not only once the window manager has put it on screen (Builds 786 to 794: the Keys, Studio and Battle Pass tests failed on Linux); KalibreBench builds again, scrolling the arrangement and drawing the Studio's window the new way (0197)

## 13 December 2026

- Take Pictures opens each plug-in in a window of Kalibre's own, kept in front while its picture is taken (0197 layer 7)
- A plug-in's own window, moved out of the rack (⧉), from an X/Y Morph corner or a Split part, is a window of Kalibre's own; ⌘W closes it too (0197 layer 7)
- A screen reader finds the tracks' names again as names you can change, and can open them to type, as with JUCE's (0197 layer 5)
- A window of Kalibre's own can hold JUCE's parts (a plug-in's own window, until stage 6), where they're placed, following them as they move (0197 layer 7)
- DAW Battle Pass's window is Kalibre's own now, not JUCE's (0197 layer 7): it looks and plays as before; ⌘W closes it, Esc still skips a celebration
- The Lua tools' windows (Midi Catalogue's, Orchestration Helper's and the others') are Kalibre's own views now, not JUCE's (0197 layer 2): Midi Catalogue's buttons and words are drawn by Kalibre's own drawing, as sharp as before
- The Clip Launcher's grid, the Drum Machine's pad rows and Drum Pads' sixteen pads are Kalibre's own views now, not JUCE's (0197 layer 2): they look and work as before, sounds and plug-ins dropped on them included
- The arrangement is Kalibre's own view now, not a JUCE one (0197 layer 2): it looks and works as before, and what's dragged onto any of Kalibre's own views, from the browser or the Finder, reaches it.
- The settings windows (File > Studio, Help > Keys, the Plug-in Manager, Library Folders, the Articulation Manager) are Kalibre's own windows now, not JUCE's (0197 layer 7): they look and close the same, and now change colour straight away with the theme; `KALIBRE_JUCE_WINDOWS=on` brings JUCE's back for a few builds.
- Layer 2 of Kalibre's own views goes on (0197): where words sit in a box, which keys are held now, and the library list's and Morph pad's arrow keys are Kalibre's own, not JUCE's (229 of JUCE's 1,104 window-side uses gone; 875 left); nothing looks or works differently.
- Kalibre's own window on Windows works with screen readers (Narrator, NVDA, JAWS) as the JUCE version's did: every control named and read the same, buttons pressed, faders stepped, a text box's words read letter by letter, word by word, and rows chosen (0197 layer 6). On Linux neither version has a screen reader yet.
- Kalibre's own window on Windows and Linux (0197 layer 6): its menus shown as Kalibre's others are, full screen and back, typing through the system's input method (Japanese, Chinese and Korean composed in place on Windows; IBus, fcitx and the Compose key on Linux, which the JUCE version's window couldn't), and on Linux sized for sharp screens as JUCE sized it. Not yet what the musician uses: the switch is layer 7.
- Tests: the window test's missing header added (Windows' build stopped on it), and the combo box test uses a menu as soon as it shows: when the tests aren't the app in front (CI's Windows always, CI's Mac now and then) JUCE's menus close themselves 50 ms after opening, and the test had waited 60 ms (Builds 772, 777).

- Kalibre's own window on Windows and Linux (0197, layer 6): a Win32 window drawn with Direct2D and DirectWrite, and an X11 window drawn with Cairo and Pango, each taking its system's mouse, wheel, keys, typing and files dragged in (from Explorer, or a file manager) as JUCE's did and showing the tip where JUCE put it; the controls' drawing compared with JUCE's on all three systems. Linux's build now also needs libcairo2-dev and libpango1.0-dev. Not used by the app yet.

- Windows and Linux: Ctrl-A in a list where several can be chosen (the
  browser's, the Plug-in Manager's) chooses every row again, as before
  layer 4; a pan knob at its centre shows its dot again. Two tests made to
  wait for CI's slower machines (a scroll bar's repeat, a list's menu).
- Every question Kalibre asks (Save the changes?, Rename the Section, the
  Export and Import windows, Split at Transients, the export queue) is in
  Kalibre's own question window now, in place of JUCE's: laid out to the
  same pixel, answering Return and Escape as before, the box to type in
  ready with its words chosen (0197 layer 6).
- VoiceOver reads Kalibre's own window as it read the old one: the same
  controls, names, values and actions (0197 layer 6; not used by any window yet).
- Kalibre's own window carries drags (a clip, a list's rows, a plug-in) and
  files dragged in from the Finder, told to the views just as before (0197
  layer 6; not used by any window yet).
- Kalibre's own window shows a control's tip when the pointer rests on it,
  by the same rules and in the same place as before (0197 layer 6; not used
  by any window yet).
- Kalibre's own window on the Mac (0197 layer 6): an ordinary Mac window that
  draws Kalibre's controls with the Mac's own drawing and takes the mouse,
  keys and the Mac's typing (Japanese and Chinese input too) itself. Not
  used for any of Kalibre's windows yet.
- The start of Kalibre's own windows (0197 layer 6): the part that decides
  which view the mouse and keys go to, and draws them, is Kalibre's own and
  proved to send the mouse exactly where JUCE does. Nothing uses it yet.
- A click on a track's name chooses and drags the track again, as before
  layer 5: the name, now Kalibre's own, had been catching the click
  itself. Kalibre's own views that let clicks through to what's behind
  them now do (a test failed first).
- Every box you type into is Kalibre's own now (0197 layer 5): the
  browser's, the Plug-in Manager's and the Articulation Manager's search
  boxes, the articulations' delay, the Studio's ports, a slider's typed
  value and a track's name. They take the same keys, clicks, undo steps and
  right-click menu as before, accents and Japanese or Chinese typing too,
  and a screen reader reads them the same. They look the same, but
  Japanese and Chinese letters are now drawn at their proper size rather
  than squeezed. A letter typed shows a little sooner (0.078 ms, was 0.102).
- The browser's plug-ins, patches, presets and sounds, the Library
  Folders, the keys, the Plug-in Manager and the Articulation Manager's
  lists are Kalibre's own now (0197 layer 4): chosen, scrolled, dragged
  from and heard by a screen reader exactly as before, held to JUCE's list
  by a test that does all of it to both and compares what each says and
  draws.
- Everything that scrolls in the window (the arrangement's bars, the mixer,
  the device rack, the offline effects, the drum grid, the Euclidean
  editor, the Studio settings, the drum machine's pads and JSFX settings)
  scrolls in Kalibre's own scroll view now (0197 layer 4), held to JUCE's
  by a test that scrolls both every way and compares what each says and
  draws: the same, pixel for pixel.
- The words beside the built-in instruments' knobs, JSFX devices' settings
  and the Articulation Manager's delay are Kalibre's own now (0197 layer 4),
  drawn exactly as before. The tests that hold Kalibre's own sliders, lists
  and labels to JUCE's now picture each alone on a solid ground: before,
  JUCE's picture had Kalibre's showing through it, which looked like small
  differences at the edges. There are none: every pixel is the same.
- Every list to choose from is Kalibre's own now (0197 layer 4): the Studio
  settings' timecode, clock and controller ports, and JSFX devices' lists
  open, choose, take the arrow keys and read to VoiceOver exactly as
  before, proved against JUCE's; they look the same. VoiceOver now hears
  when a slider, a tick or a list changes, as it did with JUCE's.
- Two tests that failed only on CI: the file panel's on Windows asked for
  "/tmp/a.wav" where Windows (and JUCE) give it the current drive; the
  timers' on the Mac failed when JUCE's own timers, not Kalibre's, were
  held up three times running (Kalibre's order is still checked).
- Every slider and knob in Kalibre is Kalibre's own now (0197 layer 4): the
  mixer's faders and knobs, the rack's modulators, the step, Euclid and drum
  editors, the built-in instruments, JSFX sliders and the rest drag, reset,
  scroll and take typed values exactly as before, proved against JUCE's
  value for value; they look the same.
- Fixed: the mouse wheel over a part of the window made Kalibre's own (since
  0197 layer 2), such as the Studio window's settings, didn't scroll what
  holds it; it goes on to it now, as it did.
- The ticks in File > Studio... and the Export and Import windows, and those
  windows' buttons, are Kalibre's own now (0197 layer 4): the same to look
  at, click and hear with a screen reader as JUCE's, pixel for pixel.
- Every button in Kalibre is Kalibre's own now (0197 layer 4): it looks,
  clicks, takes keys and is heard by a screen reader as before, proved
  against the old one click for click and pixel for pixel. A test that
  waited a fixed 50 ms for the rack to show a new device now waits for it:
  its first drawing loads the font, about 20 ms in a test build, JUCE's
  button or Kalibre's alike.
- On the Mac, with `KALIBRE_OWN_MENUS=on`, the menu bar is the Mac's own too,
  made from Kalibre's menus as each opens, and it writes each command's key
  beside it, which it didn't before (0197 layer 3). Off unless asked.
- Every Open and Save panel is asked for in Kalibre's own way
  (`kf::ui::FilePanel`, 0197 layer 3); each is still the system's own panel,
  as before.
- Every question Kalibre asks (Save the changes?, the renames, Track Delay,
  Tempo, the export and import windows, the export queue, Give To...) is
  Kalibre's own (`kf::ui::Question`, 0197 layer 3), asked inside the window
  as before; nothing to see differs.
- Every menu in Kalibre (right-clicks, buttons' menus, the plug-in menus and
  the menu bar) is built as Kalibre's own (`kf::ui::Menu`, 0197 layer 3) and
  shown as before; nothing to see differs. With `KALIBRE_OWN_MENUS=on` the
  Mac draws them itself, as its own apps' menus.
- Each track's header, the Plug-in Manager, the Keys window, the panels in
  the Export, Import and Split at Transients questions, and the devices'
  own panels (the Stereo Split's scope, the Multiband's spectrum, X/Y
  Morph's pad, Drum Pads' overview, the instruments' knobs, the
  Container's rows, the parts' columns, a JSFX's sliders) are Kalibre's
  own views; they look and work as before (0197, layer 2).
- The test that a JSFX's own window follows the theme waits for the JSFX's
  first frame to cover the window: on CI's Mac it measured the window before
  ysfx had drawn (see-through, with scraps of colour), seen in the pictures
  CI now keeps (test-pictures-macOS).

- The lower zone, the device rack's modulators, the browser and its Sounds
  tab are Kalibre's own views (0197, layer 2); they look and work as before.

- The top bar, its readouts and the transport bar along the bottom are
  Kalibre's own views (0197, layer 2); they look and work as before.

- The drum grid, step sequencer and Euclidean editor are Kalibre's own views
  (0197, layer 2). Menus from the piano roll, its CC lanes and the mixer's
  Cue strip open beside what was clicked again, not at the pointer.

- The mixer, its channel strips and the loudness panel are Kalibre's own
  views (0197, layer 2); they look as they did, pixel for pixel. The CI
  Mac's theme-test pictures are kept, to see why its JSFX picture differs.

- The Studio window (File > Studio...) and the Articulation Manager are
  Kalibre's own views (0197, layer 2); they look as they did, pixel for pixel.

- The sample editor and Library Folders are Kalibre's own views (0197, layer
  2); Kalibre's drawing draws pictures (the spectrum), on the graphics card
  too. With Spectrum chosen, a clip opened in the sample editor shows its
  spectrum at once (it waited for the button).

- Kalibre's devices follow the theme: the family's JSFX (Reverberator, the
  Drawers...) and tools (Midi Catalogue, Orchestration Helper...) take its
  grounds, words and highlight colour, light in a light theme (0198).
- Clips in the arrangement are 85% opaque, so the grid shows through them (0198).

- The piano roll, its CC lanes, Help > Keys..., the video and the offline
  effects are drawn and worked by Kalibre's own views (stage 5b, layer 2),
  each working as before; the tools keep their own pointers.

- The window no longer pauses as Kalibre opens: the graphics card is made
  ready on a thread of its own (it held the window 45 to 330 ms; on CI's
  Mac, long enough to fail a test, "transport: Go to End...").
- Kalibre's own keys, mouse and views begun (0197, layer 2, `kf::ui`): the
  keys in Help > Keys... are Kalibre's own, kept in `Keys.json` exactly as
  before (every key proved the same as JUCE's), and the Meters tab and the
  notation editor are views of Kalibre's own, drawn as before, pixel for
  pixel. JUCE still puts them on screen.
- Stage 5b begun (0197): the rest of the window (views, menus, questions,
  controls, text, windows) to be Kalibre's own, a layer at a time. Layer 1
  counts what's left (`tools/juce_uses.py --ui`: 2,024 uses), measures
  JUCE's (`KalibreBench --ui`: a menu, a question, a settings window, a
  typed character) and what a screen reader finds in the window (a test).
- The graphics card draws the arrangement, the piano roll and the meters
  by default on all three systems (stage 5, layer 6, 0196), each frame
  wherever it's drawn the quicker, measured as the view draws: a light
  frame is JUCE's as quick as before (nothing kept now), a heavy one the
  card's, only the part of the view that changed. The 100,000-note piano
  roll draws four to five times quicker. `KALIBRE_SOFTWARE_DRAWING=on` goes
  back to JUCE's drawing alone.
- Linux's card drawing cuts shapes exactly to where they're clipped: Mesa's
  software OpenGL let them half a pixel past it (CI's Linux, 0196 layer 5);
  on Windows the tests name the graphics card that drew.
- Linux draws the heavy views on the graphics card too, with OpenGL 3.3
  (stage 5, layer 5, 0196), still off unless `KALIBRE_CARD_DRAWING=on`;
  the Mac builds the same OpenGL drawing for its tests, and they now check
  that text pictures land the right way up. CI's tests fail if no card
  drawing starts, instead of passing quietly.
- Windows draws the heavy views on the graphics card too, with Direct3D 11
  (stage 5, layer 4, 0196): the same shapes, paths and text pictures as the
  Mac's Metal, still off unless `KALIBRE_CARD_DRAWING=on`. Where there's no
  card, Windows' own software Direct3D draws for the tests and JUCE for the
  app.
- The JSON test's allowance for JUCE reading "-+3" otherwise on Windows
  covers JUCE's strict reader too; the Transient Shuffler test says, if it
  ever loses a drop again, whether the device's drawing had stopped.
- The timers test that checks their order gives each side three tries:
  CI's busy Mac held up JUCE's half once and Kalibre's once, which
  reorders any timers; both must still show the right order.
- Fixes from CI: an AIFF's cue notes had their lengths written wrong on
  Windows (Kalibre read a copy of the text that was already gone; caught on
  the Mac too by AddressSanitizer, with a new core test); a WAV, AIFF, FLAC
  or Ogg file named `.mp3` is read as what it is, not as JUCE's noise; the
  made-up MP3 test leaves out the one file whose JUCE result comes from
  memory JUCE never set, and allows the sound inside damaged frames to
  differ in 1 file in 100, all else exact; the JSON test allows for JUCE
  reading "-+3" otherwise on Windows (Kalibre reads it one way everywhere);
  a test that overdue timers come most overdue first, as JUCE's.
- The graphics card can draw the arrangement, the piano roll and the
  Meters tab on the Mac when a frame has a lot in it (decision 0196, layer
  3), switched on with `KALIBRE_CARD_DRAWING=on` for now: a piano roll
  showing a whole 100,000-note clip scrolls at 30 frames a second instead
  of 2, and looks the same.
- The arrangement, the piano roll and the Meters tab draw through
  Kalibre's own drawing layer (`kf::draw`, decision 0196, layer 2), the
  same pixels as before. They now draw only the notes that can be seen:
  a clip of 20,000 notes drew all of them on every frame, and now draws
  the few dozen on screen.
- KalibreRender (the tool that makes the user guide's pictures) no longer
  writes Kalibre's real settings, studio file and an autosave when it's run
  on a Mac: its folders are a scratch folder's, as the tests' are.
- Stage 5, the window, begins (decision 0196): KalibreBench now measures
  the real window on the real screen (`--screen`, `screen.*`): how long
  each frame takes to draw and how many reach the screen a second. The
  first numbers: the arrangement and the mixer keep up with the screen;
  the piano roll with a 100,000-note clip manages about one frame a second.
- Tests: the check that a hung plug-in helper holds the audio thread no
  longer than its deadline now calls from a real-time thread, as Kalibre's
  audio thread is; on an ordinary thread a busy CI Mac woke it 3 ms late.
  The made-up MP3 test prints a failing file's bytes, and reads such files
  again with `KALIBRE_MP3_REPLAY`, so a difference found on Linux's CI can
  be looked at on the Mac.
- Every sound Kalibre writes (exports as WAV, AIFF or FLAC, recordings,
  freezes, bounces, sample edits) is now written by Kalibre's own code,
  byte for byte the same files as before. Recording no longer makes the
  audio thread take a lock to wake the writer (decision 0195, layer 6).
- Every sound Kalibre reads (samples, clips, the Sounds tab, imports,
  bounces) is now read by Kalibre's own code instead of JUCE's, chosen by
  the file's extension as JUCE chose; the same sound, sample for sample.
  `KALIBRE_JUCE_AUDIO_FILES=on` brings back JUCE's for a few builds
  (decision 0195, layer 6).
- Kalibre's own framework reads Opus files (`.opus`) with its own copy of
  the Opus decoder, the one JUCE carries, getting the same sound bit for
  bit as JUCE's reader on 400 made-up files of 1 to 8 channels, whole or
  damaged; not used by Kalibre yet (decision 0195, layer 5).
- The tests' equality check keeps a copy of what it compares: it had kept a
  reference into text that was already gone, so Windows' CI read a WAV's
  tags back as nothing though Kalibre had read them right (found with the
  address sanitizer, which named the same line).
- Kalibre's own MP3 reader, for where JUCE reads MP3 with a decoder of its
  own (Linux, and Windows): it finds the frames as JUCE's does, so every
  file has the same length and every sample is in its place, and decodes
  them with minimp3 (a small free decoder, downloaded with the musician's
  yes), following JUCE's decoder where the two differ. Proved against
  JUCE's on 98 MP3s at every rate, 504 made up and damaged, and 300 real
  MP3s from the sample drive, all the same to within a millionth in real
  music; a third faster. Not used by any file yet (stage 4, layer 6 makes
  it the default) (0195, layer 5).
- CI's builds, which had failed on every system since stage 4's layer 2:
  Windows builds again (the Windows Media reader's helper couldn't be
  returned from a function); Kalibre's own AIFF reader reads silence from a
  damaged AIFF whose sound chunk it never reaches, instead of the file's
  own header bytes (JUCE's reads from a place it never set, whatever was in
  that memory, which is why Linux's results differed from the Mac's); and
  a number in a JSON or text file with an exponent too long for an int is
  read as JUCE's code reads it in practice, the same on every system (it
  had been left to each compiler). Windows' tag test now prints what it
  wrote and read when it fails, to find why only Windows loses them.
- Kalibre's own CoreAudio asks the device for its buffer sizes each time,
  as JUCE does, instead of keeping the list from when it looked for
  devices. A device whose range was changing at that moment (CI's virtual
  one) made Kalibre's open at 15 samples where JUCE's opened at 16: the
  latency test that failed now and then on CI's Mac.

## 12 December 2026

- Kalibre's own audio files (stage 4, layer 5): MP3, M4A, Apple Lossless,
  AAC and CAF read through the Mac's own decoder (Core Audio) and Windows'
  (Windows Media), as JUCE reads them, a CAF's tempo and key and a surround
  file's channel order too. Proved the same, sample for sample, on a test
  set, 2500 made-up CAF files and 250 MP3s from the sample drive. Not used
  by Kalibre yet (layer 6); Linux's MP3 waits for a yes to download minimp3.
- Windows and Linux build again: the patch sources' search of every drive
  (Engine's and UVI's libraries) had been moved onto Kalibre's own files,
  which can't list drives yet; it uses JUCE's list again, converted. The
  Mac never builds that code, so only CI saw it.
- Kalibre decodes FLAC and Ogg Vorbis with its own copy of their decoders
  (stage 4 layer 4, 0195), built from the source JUCE already brings and
  kept apart from JUCE's copy: every file tried decodes to the same
  samples as with JUCE, at the same speed. Nothing uses it yet.
- Kalibre's own reader reads WAV and AIFF straight from the file mapped
  into memory, and finds waveform levels (stage 4 layer 3, 0195): the same
  samples and levels as today, 2 to 3 times faster. Nothing uses it yet.
- Kalibre's text compares plain-letter names without copying them, so a
  damaged sound file full of markers opens in a tenth of the time.
- Kalibre's own WAV and AIFF reader and writer (stage 4 layer 2, decision
  0195): every file in the test set, and thousands made up by chance,
  read the same as with JUCE, tag for tag and sample for sample, and
  written files are JUCE's byte for byte. Reading is 3 to 4 times faster.
  Nothing uses it yet: layer 6 switches it on.
- The rest of the views (the arrangement, the browser, the device rack,
  the library, the mixer, the menus, the plug-in manager and the others)
  keep their own text in Kalibre's types, converted only where JUCE draws
  it (stage 3 layer 6, the views' second pass, by hand).
- Words on screen that the conversion had changed put back: the File menu
  was named "kf::File", and so were hints such as "File > New from
  Template" in the message line, the agents' tools, the video view and the
  backup and tempo dialogs.
- Some of the views (the arrangement's tools, CC lanes, meters, notation,
  the Note Splitter, the piano roll's tools, the settings windows) keep
  their own text in Kalibre's types, converted only where JUCE draws it
  (stage 3 layer 6, the views' first pass).
- A test of the timers' order spaced its events further apart: CI's busy
  Mac ran JUCE's own timers late enough to swap two 5 ms apart, so the
  test was checking the machine, not the timers. What it checks is
  unchanged.
- Kalibre's own framework, stage 4 designed (decision 0195): Kalibre's own
  audio file readers and writers, measured first. Layer 1 begun: an app
  test writes a set of every kind of sound file Kalibre reads (WAV, AIFF,
  FLAC, Ogg, at every depth, rate and channel count, with tags and loops,
  and damaged ones) and times JUCE reading them, the numbers Kalibre's own
  must match or beat.
- The orchestral tools (the export queue, the library database, track
  presets, freezing what's heaviest), audio editing and presets moved onto
  Kalibre's own text and files (stage 3 layer 6).
- The agents' tools, REAPER scripts, Random songs and Fix Note Timings and
  Volume moved onto Kalibre's own text and files (stage 3 layer 6).
- The Controller (what every command goes through) takes Kalibre's own
  text and files for its commands, and writes the info line in Kalibre's
  own text (stage 3 layer 6). Nothing changes for the musician.
- The browser's Patches tab (reading SINE, Kontakt, Engine and UVI's
  lists, the kept patches, the articulation maps found) and loading an .nki
  into Kontakt moved onto Kalibre's own text and files (stage 3 layer 6).
  Kontakt states kept before are still found.
- The song file commands (Archive, Collect and Save, Relink, templates,
  Final Cut XML, MusicXML, DAWproject, video, articulation maps) and the
  message line moved onto Kalibre's own text and files (stage 3 layer 6,
  the app's first folder). Nothing changes for the musician; their tests
  pass as before.
- Kalibre's own framework, stage 3 layer 6 begun: every built-in device
  (the instruments, Hardware Insert, Container, Multiband, Stereo Split,
  X/Y Morph, the drums, the JSFX devices and the Lua and Gfx tools) now
  saves and loads its settings with Kalibre's own code, not JUCE's. A test
  written first on JUCE's code proves every saved song opens the same.
- The engine's messages, timers and background threads, and the Lua and Gfx
  tools' own text and files, moved onto Kalibre's own framework (stage 3
  layer 6). Nothing changes for the musician.
- Plug-ins' saved settings in a song, ARA's archive and Kalibre's own VST3
  hosting's state are written and read with Kalibre's own base 64 and XML
  (the same text as before, proved by the hosting test byte for byte).
  `tools/juce_uses.py` now shows the uses at JUCE's edge (a JUCE class's
  own calls) apart from those that can move now.
- Presets are written and read with Kalibre's own JSON, base 64 and files;
  a test proves a saved preset is byte for byte what JUCE wrote. Kalibre's
  own text and file types now take JUCE's where they're asked for, so the
  app's folders can move one at a time.
- A core test of the timers asked for at least 60 ticks a second from a
  10 ms timer; CI's busy Mac gave 25 (a command-line program's waits run
  late there, as they do for JUCE's). It now checks the timers tick again
  and again and never too fast; the rate against JUCE's stays in the app's
  side-by-side test.
- Kalibre's own framework, stage 3, layer 5: XML, JSON and device state
  without JUCE (`kf::XmlElement`, `kf::json`, `kf::ValueTree`), written
  and read byte for byte as JUCE's, so every song, setting and preset
  saved before opens as it did; proved on random and deliberately damaged
  files (0194, `docs/framework/xml-json.md`). Not used by Kalibre yet.
- Kalibre's own framework, stage 3, layer 4: threads, timers and messages
  without JUCE (`kf::Thread`, `kf::Timer`, `kf::messages::post`,
  `kf::AsyncUpdater`, `kf::ChangeBroadcaster`), run on JUCE's message loop
  until Kalibre has its own window; proved against JUCE's: the same
  priorities and names, messages in the same order, timers as often and
  as on time (0194, `docs/framework/threads.md`). Not used by Kalibre yet.
- The drum grid's Random always gives a new groove: two of Good Idea's
  ideas could make the same one (about one click in a thousand), so the
  click changed nothing, and a test failed now and then on CI's Linux.
- Kalibre's own framework, stage 3, layer 3: `kf::File`, files and folders
  without JUCE (`Source/Framework/Files.*`), proved against JUCE's `File`
  on 20,000 paths, 3,432 folder searches, 3,000 texts written byte for
  byte and 1,500 changes to twin folders, with no differences; not used by
  Kalibre yet (0194, `docs/framework/files.md`).
- Plug-ins apart: a plug-in turned off by hand isn't loaded in a helper
  either, and says it's turned off; Take Pictures photographs a plug-in
  apart from its helper's own picture of its window on the Mac and Windows,
  where reading the screen gave Kalibre's window under it. The "taken out"
  test asks which graph it has: Kalibre's own lets go of a plug-in once its
  plan is replaced, not a block later as JUCE's. The three tests that
  failed with Kalibre's own way switched on (0192).
- A change that makes a track's MIDI denser (a controller drawn thick, a
  burst of notes) has room for it at once: the graph's plan is made again
  as the song changes, not when its timer next looks, up to a tenth of a
  second later, during which a burst could be cut short. It was why the
  "burst of MIDI" test failed now and then on CI's Mac (layer 5 of stage 2).
- Stage 2 of Kalibre's own framework is green on every system (Mac,
  Windows, Linux). Stage 3 begins (0194): Kalibre's own text, files,
  threads and messages in place of JUCE's, measured first;
  `tools/juce_uses.py` counts JUCE's foundation types folder by folder.
- Kalibre's own text, `kf::String` (0194, layer 2): the UTF-8 Core keeps,
  with the calls Kalibre used from JUCE's String and the same answers,
  proved on 20,000 strings made by chance. Nothing uses it yet. A clean
  build measured first: 231 s here, half of it JUCE's modules compiled
  again for each program.
- Kalibre's own VST3 hosting on Linux holds the plug-in's window as JUCE's
  hosting does (0192, layer 6): it was drawn where its place had been when
  it opened, not where Kalibre had moved it since (CI's pictures showed it
  20 pixels up and to the left). After the plug-in resizes itself, and once
  attached, the holder's own window is put back where Kalibre shows it, as
  JUCE's hosting does on Windows and Linux. CI keeps Windows' pictures too,
  and both systems' pictures after the window is made bigger.
- And when it moves inside Kalibre (the rack scrolled, the lower zone
  reshaped), not only when it resizes: on Linux the plug-in was still drawn
  where it had opened. The own-hosting window test's backdrop has room for
  the window made bigger (its pictures were cut to 420 by 320).
- The test of the own-hosted plug-in's window in its helper waits for it
  to be drawn, as the in-process test does (on Linux it's mapped and
  painted a while after it's shown), with JUCE's hosting in the same helper
  first as the control.
- ARA plug-ins (Melodyne) play apart (0192, layer 7): the ARA session runs
  in the plug-in's helper, and Kalibre sends it the track's clips, tempo
  and bars as one message, where the session was in Kalibre before. Its
  edits, its news and its archive come back to Kalibre as before. When the
  helper crashes, Kalibre doesn't wait for it and keeps the last edit it
  gave. A plug-in is no longer bound to its ARA session while it's
  prepared to play (ARA forbids it): it's stopped for the moment.
- The last of stage 1's parity list tested both ways, in Kalibre and apart:
  a track frozen; the words when a plug-in can't be opened; programs (the
  list, the one chosen, renamed, its sound after); a knob the plug-in turns
  itself reaching Kalibre's listeners; last touched and MIDI learn.
- A file dropped on a plug-in apart (Kontakt's .nki, 0190) is dropped on
  its own view in its helper, not on Kalibre's stand-in. Sideways swipes
  over a plug-in apart move the rack as over one in Kalibre: its helper
  sees them and passes them on.
- CI runs every app test a second time with Kalibre's own way switched on
  (plug-ins apart, Kalibre's own hosting), on all three systems, and shows
  what failed in the run's summary. Recorded, not yet blocking.
- Plug-ins apart, a little quicker at small blocks: Kalibre rings a helper
  only when it's asleep, and a helper rings Kalibre only when Kalibre is;
  on the Mac (14.4 on) a helper sleeps on the call's number itself, woken
  more cheaply than through a socket. 64 synths apart at 64 samples: 80.8%
  of real time to 76.7% (in Kalibre, 8.3%). KalibreBench plays its blocks
  on a real-time thread as the sound card does, and `--apart` measures
  only in Kalibre against apart. Where the rest goes, and the next step,
  are in docs/framework/plugins-apart.md (Speed).
- Stage 2 of Kalibre's own framework begun (0193): the engine's own. Its
  first piece works out the graph's shape (the order the song's parts
  play in, the delays that line paths up, what's heard when rendering) in
  Kalibre's own code, `kf::graph`, used by the parallel graph in place of
  the same work done on JUCE's graph. Nothing heard changes.
- Plug-ins apart, from an audit of stage 1's seven layers: a request to a
  helper made after one that wasn't answered in time waits for that
  answer first (it could land over the new request); a hung ARA helper
  (Melodyne) no longer holds Kalibre's window; Load Again after a crash
  keeps Melodyne's edits made since the last save; a helper stops playing
  its plug-in before releasing it or joining it to ARA, and Kalibre ends
  an ARA session with its plug-in stopped; a helper from another build is
  refused. Each with a test.
- Stage 2, layer 2 planned (`docs/framework/graph.md`): Kalibre's own nodes
  and connections, in five steps, with its parity list.
- Stage 2, layer 2 begun, off unless `KALIBRE_OWN_GRAPH=on`: Kalibre
  prepares and plays the graph's nodes itself, with no block handed to
  JUCE's graph after a change. A song renders the same sample for sample,
  and every node is prepared and released at the same moments as before.
  CI's "own way" pass runs with it.
- Kalibre's own VST3 hosting on Linux (off unless `KALIBRE_OWN_HOSTING`)
  attaches a plug-in's window as soon as its holder is made, as JUCE's
  does: waiting until it showed, a window could stay blank for good (CI's
  Linux run, a plug-in apart).
- Kalibre's own ALSA and WASAPI offer every sample rate JUCE's do (24, 64,
  128, 256 and 512 kHz were missing: JUCE doubles 8, 11.025 and 12 kHz up
  to 768 kHz). CI's Windows machine now allows recording, so the tests can
  hear the virtual cable's other end, and they find it by the name this
  VB-CABLE gives it ("Speakers (VB-Audio Virtual Cable)").
- A plug-in helper that crashes on Linux is heard at once again: it no longer
  leaves a core dump for the system's crash reporter, which could take
  seconds, during which Kalibre couldn't tell it had gone (CI: 4.9 s).
- The test of a plug-in's window shown by its helper with Kalibre's hosting
  counts a picture as drawn only if it shows the test plug-in: on CI's Linux
  screen, JUCE's side once caught a file browser some other test had left
  open there, and the test took that for the plug-in (failed twice).
- The test that nothing is allocated on the audio thread counted with a
  per-thread flag, which could itself allocate on a thread's first use and
  crash the tests (CI's Mac, "Bus error"); it asks which thread by its id now.
  And on macOS 15 (CI's) the allocator's logger isn't called at all, so the
  counter saw nothing there; where that's so, it wraps each malloc zone's
  own entry points instead while it watches. Its self-check allocates in a
  way the optimiser can't remove (CI's Release build had removed it).
- Kalibre's own MIDI ports on Windows (`kf::winmidi`, WinMM) and Linux
  (`kf::alsamidi`, ALSA's sequencer), as on the Mac, with
  `KALIBRE_OWN_DEVICES=on`: the same names and identifiers as JUCE's, so
  songs find their ports either way; MIDI clock to other gear held until its
  time on a thread of the output's own. The MIDI tests now run on all three
  systems (`Tests/App/TestOwnMidi.cpp`); CI's Linux machines load ALSA's
  sequencer for them.
- On Windows, Kalibre's own WASAPI (`kf::wasapi`, with
  `KALIBRE_OWN_DEVICES=on`): JUCE's three "Windows Audio" ways (shared,
  exclusive, low latency), each with a Kalibre's own in its place. CI's
  Windows machine now has a virtual sound card (VB-CABLE, its driver's
  signature checked first) so it can be tested, real sound through.
- On Linux, Kalibre's own ALSA and JACK (`kf::alsa`, `kf::jack`, with
  `KALIBRE_OWN_DEVICES=on`): "ALSA (Kalibre)" and "JACK (Kalibre)" in place
  of JUCE's, the same devices by the same names, tested on CI with a test
  device and a JACK server of their own (CI installs jackd2).
- Kalibre's own CoreMIDI (`kf::coremidi`, with `KALIBRE_OWN_DEVICES=on`):
  MIDI keyboards heard, and MIDI clock and control surface lights sent,
  through the Mac's CoreMIDI itself, the same ports by the same names and
  identifiers as JUCE's; a keyboard plugged in later heard too; clock handed
  to the Mac with its time instead of a thread that waits.
- Kalibre's own CoreAudio (`KALIBRE_OWN_DEVICES=on`) now plays an output and
  an input on different devices (the MacBook's speakers and microphone, say)
  joined in a private aggregate device, as JUCE's does, taken away again
  when closed; follows devices plugged in and out (a device unplugged while
  playing goes quiet and says so, and Kalibre moves to another); and starts
  again at the new rate when another app changes it. Tests do each with a
  private stand-in device, nothing the musician has set changed.
- Stage 2, layer 6 begun: Kalibre's own CoreAudio on the Mac
  (`kf::coreaudio`, new), off unless `KALIBRE_OWN_DEVICES=on`. It lists the
  Mac's devices as JUCE's does (the same names, channel names, sample rates
  and buffer sizes: a test compares every device), plays one with its
  inputs and outputs at the size asked, hands its audio workgroup on to the
  graph's workers, and reports the same latency as JUCE's. Settings' audio
  page and Audio.xml work as before. Not yet: an input on another device
  than the output, devices plugged in or out while open, Windows and Linux,
  and MIDI devices.
- Stage 2, layer 5: a burst of MIDI (2,000 controller moves in one block)
  no longer makes the audio thread ask for memory, which can be heard as a
  click. Each track's MIDI room is made beforehand from the busiest stretch
  of its own song (`kf::events`, new); what's handed on from it gets as
  much, plug-ins played in pieces too. Anything past the room (live input,
  a plug-in's own MIDI) is left out and counted, never made room for while
  playing. A test plays a busy song, notes, automation, modulators, sends,
  delays and a loop, for 400 blocks and counts every allocation on the
  audio thread: none, with JUCE's graph or Kalibre's own.
- Stage 2, layer 4: automation costs about a third of what it did (128
  automated tracks: 47% of the processor's time to 31%), and a modulator
  (an LFO, an envelope) now glides a plug-in's knob through each block
  instead of jumping once a block: a fast LFO no longer steps.
- Stage 2, layer 3: a change remakes only what it touched. Moving a note in
  a 2,000-track song brings the engine up to date in 5 ms, not 25; in a
  128-track song about 1 ms. A track added with Kalibre's own graph:
  26 ms at 2,000 tracks (JUCE's graph: 11 seconds). KalibreBench measures
  a moved note and fader too, and `--changes` alone.
- The test of a file dropped on a plug-in's window (Mac) reads the plug-in's
  state as JUCE's VST3 hosting gives it (base64 inside its XML), not as
  text: the drop always arrived, in Kalibre and apart, but the test
  couldn't see it.
- The graph's shape (`kf::graph`) builds on Linux again: its header says
  where `size_t` comes from (CI's Linux app build stopped there).
- Stage 2, layer 2 built (still off unless `KALIBRE_OWN_GRAPH=on`): Kalibre
  holds the graph's parts and connections itself, by the same rules as
  JUCE's graph, and a change made while playing is no longer heard (the
  delay lines carry on; JUCE's graph emptied them). Off, nothing changes.
- A UAT of stage 1 (`docs/uat/2026-12-12/`): a five-track song, every
  plug-in apart (XO, Pianoteq, Serum, Apple's synth and effects), built by
  an agent; it cancels against the same song in Kalibre. Pianoteq 9.2.1
  stopped Kalibre in Kalibre's process, twice; apart it played.
- Plug-ins apart: a program renamed shows the name the plug-in kept (some
  don't take a new one), as in Kalibre; found by CI on the new programs test.

## 11 December 2026

- Windows builds again: Kalibre's own VST3 hosting named JUCE's `Rectangle`
  plainly, which Windows' own `Rectangle` made ambiguous (0192, layer 6).
  CI's Linux tests now keep the own-hosting window pictures they compare,
  to find why those three tests fail there.
- Begun, plug-ins apart layer 6 (0192): Kalibre's own VST3 hosting,
  straight on the VST3 standard (`Source/Engine/Vst3Host.*`), not used
  yet. A test plug-in the build makes and never installs (Kalibre Test
  Plugin, VST3 and on the Mac AU) plays the same through it and through
  JUCE's hosting, bit for bit: sound, notes, MIDI out, controllers, knobs
  moved, the song's position, latency, a sidechain, a second output,
  programs, and its state, kept as the same bytes by both.
- Kalibre's own VST3 hosting can be chosen (`KALIBRE_OWN_HOSTING=vst3`;
  off unless asked, until its list is all green), and a plug-in's helper
  is told the choice: the test plug-in, apart, nulls through either.
- Kalibre's own VST3 hosting shows a plug-in's own window, as JUCE's does
  (the same size, resizing and picture, pixel for pixel), in Kalibre and
  in its helper. A stand-in window no longer passes on a VST3 window's
  least size of 0 (JUCE warned about it).
- Kalibre's own Audio Unit hosting, on the Mac (`Source/Engine/AuHost.*`;
  `KALIBRE_OWN_HOSTING=au`, off unless asked): the test plug-in's AU,
  made known to the tests only and never installed, plays, keeps its
  state and shows its window exactly as through JUCE's hosting. The VST3
  host now files parameters in the plug-in's own groups and uses its own
  bypass, as JUCE's does; the test plug-in has a group to show it.
- Kalibre's own VST3 hosting answers a plug-in as JUCE's does when it asks
  to restart (a reset, or set up again when its buses change), says its
  state changed (the song marked to save), or changes its program list or
  parameter names; a knob it turns itself is told to Kalibre the same way
  through both hostings (tested, VST3 and AU).
- The test that a plug-in helper's waiting call sleeps gives each call 20 ms
  instead of 2.7: CI's busy Mac woke the helper late and failed it (Build
  534); a spinning wait still shows.
- Layer 7 begun: Kalibre ARA Test Plugin, built with the tests and never
  installed, and Kalibre's first ARA test (it reads Kalibre's recording and
  tempo, plays its regions, keeps its edit in the song). Kalibre's ARA host
  now asks the plug-in for its news (analysis done, content changed) several
  times a second, and tells a plug-in its archive is of the plug-in's own kind
  (Kalibre's own name made a careful plug-in refuse to open its edits).
- ARA apart designed: Kalibre's own ARA calls between processes, the
  musician's choice over Celemony's draft (session log).
- Faster, with plug-ins apart (the switch, off by default, 0192):
  plug-ins apart beside each other play at the same time, a block with
  automation goes to a helper in one call instead of sixteen, and waiting
  for a helper no longer keeps a core busy on the Mac and Windows. On the
  Mac a helper plays in Kalibre's audio workgroup, as Kalibre's own audio
  threads do. The
  heavily automated 128-track test song, every synth apart, went from
  missing 224 blocks to none. KalibreBench measures plug-ins apart.
- New, with plug-ins apart (the switch, off by default, 0192): a plug-in
  that crashes stops only itself. The message line says which, on which
  track, and why, with **Load Again**, which brings it back with its
  settings as last kept and the knobs turned since. Its helper writes a
  crash report naming it, beside Kalibre's (Help > Show Crash Reports),
  never taken for a crash of Kalibre's. A save right after such a crash
  no longer loses the plug-in's settings.
- Fixed: the plug-ins-apart test of a crashing helper failed now and then
  on CI's Linux: the crash was heard at once, as it should be, but the
  test asked straight after whether the process had ended, a moment before
  Linux counts it so. It waits for that now (0192).
- New: plug-ins apart, layer 3 (0192): a plug-in apart shows its own
  window, in the rack (fitted, cut and shrunk as now) or a window of its
  own. The helper keeps its window exactly over Kalibre's place for it;
  keys it doesn't use still reach Kalibre (Space plays); its picture for
  the browser is taken by the helper. Still off unless
  `KALIBRE_PLUGINS_APART=all`.
- New: plug-ins apart, layer 2 (0192): a plug-in can play in a helper
  process of its own behind a stand-in (`Source/Engine/PluginApart.*`),
  with its sound, MIDI, play head, parameters and their automation, states,
  programs, latency and buses. Off unless `KALIBRE_PLUGINS_APART=all`.
  Proved by phase cancellation tests (`Tests/App/TestApartPlugins.cpp`):
  Kalibre Synth alone, a whole song with heavy automation and LFOs, and
  five test devices (MIDI out, latency, a parameter, a sidechain, several
  outputs) each null exactly against JUCE's way. Every framework part that
  touches sound now needs such a test (`docs/framework/README.md`,
  "Proving parity").
- New: stage 1 of Kalibre's own framework designed (0192): each plug-in in a
  helper process of its own, behind a stand-in, so a plug-in's crash stops
  only its sound; in seven layers, with a parity list
  (`docs/framework/plugins-apart.md`). Its first layer, `kf::apart`, the
  channel a block of sound goes through between Kalibre and a helper, made
  and tested (`docs/framework/apart-channel.md`). Nothing in Kalibre uses it
  yet.
- New: Kalibre's own framework begun (0191, stage 0 of
  `docs/research/OWN-FRAMEWORK.md`), with its manual in `docs/framework/`:
  a page for every part, a template, and where to look when something
  breaks. Its first part, `kf::folders`: every place that keeps a file of
  Kalibre's own asks it, and `KALIBRE_FOLDERS` moves them all (nothing moves
  unless it's set). Its aims, the musician's: nothing lost or worse than
  with JUCE (each part proved both ways, with a parity list), hundreds of
  tracks, heavy automation and modulation, a window that answers within a
  frame, rock-solid stability.
- New: KalibreBench, how fast Kalibre is, measured the same way on every
  build: sound with 16 to 256 tracks, 128 tracks with heavy automation and
  modulators, changes while playing, a 5,000-track song saved, read and
  opened, the window drawn, an edit answered, memory. CI runs it on all
  three systems and keeps the numbers (`bench-macOS` and the others).
- Changed: the app tests run with Kalibre's folders in a scratch folder,
  not the computer's real settings, plug-in list and autosaves.
- New: `docs/research/OWN-FRAMEWORK.md`, what Kalibre depends on (JUCE
  and ten other libraries) and a plan, in stages, for moving from JUCE to a
  framework of Kalibre's own. Nothing in Kalibre changed.
- Fixed: a plug-in, patch or preset put on a new track from the browser
  came in unloaded when Load Instruments Only When Needed was on, though its
  track was chosen; a Kontakt patch then opened Kontakt empty. It loads at
  once now, and Kontakt's .nki is dropped (0190).
- Fixed: a Kontakt patch from the Patches tab opened Kontakt with nothing
  loaded: the .nki was handed to Kalibre's own window instead of Kontakt's,
  and Kontakt's state, a little different each time it's read, was never
  seen to settle. It's dropped on Kontakt's own view now, and a load is
  seen by the state's size (0190).
- Fixed: Kalibre crashed choosing a track with a SINE patch from the Patches
  tab (Build 489's crash report): SINE Player couldn't read the settings
  Kalibre wrote for it. They now hold everything a new SINE writes (0190).
- Fixed: the Transient Shuffler Print test failed on a Retina Mac every
  time and on CI's Windows now and then. It aimed its clicks in the JSFX's
  Retina pixels, twice too far, and could drop the second sample while the
  JSFX was still taking the first, which lost it. It moved the real mouse
  pointer too; it doesn't now. EQ Drawer's drawing test aimed the same
  way. Nothing in Kalibre changed.
- Fixed: the Drawer sliders test failed now and then on CI's Mac (Builds
  478, 488): it gave the Show Sliders click 20 ms to arrive; it waits for
  it now. Nothing in Kalibre changed (0154).
- Changed: **File > Import…** opens one window holding every import, in
  groups, as File > Export… does; the menu's six import items are gone.
  DAWproject Tracks' question became a tick beside it, **Bring Them In
  Turned Off**, kept between runs. ⌘I still imports audio or MIDI (0189).
- Fixed: two of the day's new tests failed on CI's Mac (Build 482): the
  DAWproject one left tracks chosen that undo had taken away, and the
  Kontakt one gave the hidden window too little time (0187, 0188).
- Changed: **Import DAWproject Tracks…** takes several files at once (one
  undo step) and asks whether to bring the tracks in turned off (their
  plug-ins not loaded, settings kept). What comes in is no longer chosen,
  so with Load Instruments Only When Needed a template too big for the
  computer doesn't load all at once (0188).
- New: **Track > Activate Plug-ins** and **Deactivate Plug-ins**, for every
  plug-in on the chosen tracks at once (0188).
- Changed: the Patches tab keeps what it found (Patches.json, beside the
  plug-in list) and shows it at once, in a new build too, as the plug-ins
  are; **Look Again** reads the players' lists again (0187).
- Fixed: Kalibre asked macOS for Apple Photos: it looked for Engine Player's
  libraries through every folder of the home folder. It now reads Engine's
  own list of its libraries, and looks in no folders for them (0187).
- Fixed: Kalibre crashed loading a Kontakt patch from the Patches tab
  (Build 473's crash report), and Kontakt opened with nothing loaded. The
  .nki is now dropped on Kontakt's window in the rack, after Kontakt has had
  two seconds to get ready, and again if it didn't take it (0187).

## 10 December 2026

- Fixed: Kalibre crashed closing Kontakt 8's window of its own (Build 471's
  crash report). A plug-in's window is now closed while it's still in its
  window, as VST3 plug-ins expect, and only then hidden; the same for X/Y
  Morph corners, Multiband and Split parts, Take Pictures and quitting (0186).
- Fixed: plug-ins deleted from the computer stayed in the browser, the menus
  and the Plug-in Manager. Kalibre now forgets them as it opens and as every
  scan starts, and says which; one on a drive that isn't connected is kept
  (0186).
- New: `docs/sessions/2026-12-10-chat-history-part-2.md`, this session's
  chat backed up.
- Changed: the docs and code call the DAW whose ideas came to Kalibre on
  9 December "an orchestral DAW" instead of by its name, so they're about
  Kalibre; its research page is `docs/research/ORCHESTRAL-DAW.md`, without
  links to its manual.
- New: the **Plug-ins and Patches tabs** are ordered as the Sounds tab is:
  **By Type** (By Player) or **By Developer**, a heading for each maker;
  **A to Z**, **Z to A** or **Shuffle** (and, for patches, as each library
  lists them); a **star** on every row to keep it as a favourite, and
  **★ Only** to show just those. Kept for next time (0185).
- New: the Articulation Manager's **Import Folder…** reads every map in a
  folder and the folders inside it, each map keeping its folder (shown
  beside it, searched with the new Search, and a submenu each in the piano
  roll's Articulation Map menu). Maps of one name in different folders stay
  apart (0185).
- New: **a patch's articulation map**: right-click a patch in the Patches
  tab, Articulation Map, for Kalibre's guesses from your Cubase expression
  maps (Art Conductor's found by themselves), Choose a Map… or None; Link
  This Library's Maps… for a whole library at once. **+ Track** then puts
  the map on the new track with By Length on, one undo step (0184).
- New: the browser's **Patches** tab: every patch of SINE Player, Kontakt
  and Engine Player on this computer, read from each player's own list,
  under a heading for each, with a search. **+ Track** (or a double-click)
  puts the patch on a new track named after it, loaded, without opening the
  player; the message line says when the player has it. SINE's track gets
  SINE's articulations too (0183).
- New: **UVI soundbanks** in the Patches tab, under UVI: each .ufs in UVI
  Portal's folder. **+ Track** puts Falcon on a new track with the
  soundbank's main preset, or Falcon's browser opened at its presets to
  choose one (0183).
- Changed: a plug-in added on a new track from the browser gets its
  library's settings and, for SINE, its articulation map, as one added to
  a chosen track always did (0183).
- New: **a SINE track's articulation map from SINE itself**: every
  articulation SINE has for the instrument, with its keyswitch, named
  "Celli (SINE)"; made when SINE is added, and changed when you choose
  another instrument in SINE's window. A map you chose yourself stays (0182).
- New, a test: Track > Library Settings > **Load an .nki by Dropping It…**,
  **…by Wrapping It…** and **…Both Ways, to Compare…**, for a Kontakt track:
  an .nki loaded without opening Kontakt, the message line saying what each
  way did. A dropped .nki loads at once the next time (0182).
- Changed: **File > Export…** opens one window holding every export, in four
  groups (The Mix and its loudnesses, Tracks and Notes, For Other Programs,
  In One Go); a click starts that export as before. Clean Up MusicXML's
  Timing is a tick in it now; ⇧⌘E still exports the mix (0181).
- New: **Context Quantise** (⇧Q, Edit, a right-click on Quantise; Context
  Quantise Audio on an audio clip): quantises to the grid value but keeps
  each beat's feel, straight, triplet or dotted, so four on the floor and a
  triplet fill both stay as played (0180).
- New: **By Length** in the piano roll's bar, for a track with an
  articulation map: notes with no articulation of their own play one by how
  long they sound (spiccato, staccato, marcato, sustain, legato for a line's
  touching notes); shown outlined in the articulation lane (0179).
- Changed: **Play Chords** keeps the notes' rhythm and movement: triplet
  staccatos in C played as E minor stay triplet staccatos, now spelling E
  minor; an arpeggio keeps its shape; a chord covers the harmony until it
  changes, a bar at most (0177, amended).
- New: **Give the Chosen Notes To…** (the piano roll's Select menu, and Edit):
  the notes chosen (a chord's top line, its roots, any you pick) copied or
  moved to the tracks you tick, at the same place in the song (0178).

## 9 December 2026

- New: ideas from the orchestral DAW, in Kalibre's way (decisions 0157-0168):
  - **Edit > Double an Octave Up / Down** and **Remove Duplicate Notes**;
    **Track > Rename the Chosen Tracks…** (Horn 1 to 4) and **Duplicate
    Several Times…**.
  - **View > Note Colours** (by track, velocity or pitch) and **Chord Tones
    on Notes** (R, 3, b3, 5, b7… on each note).
  - **Playable ranges**: the keys an instrument can't play dimmed, read from
    the track's name, or set with **Track > Playable Range…**.
  - **Who doubles a note**: point at a note, and the tracks playing it too
    are outlined in the arrangement and named in the message line. **Track
    > Carry On in the Same Combination** arms them all for what's next.
  - **The harmony lane**: double-click the chord lane to type a chord
    (Cm7, C/E); drag the change between two; right-click to revoice the
    notes under it (invert, open, close, fit to the chord, smooth voice
    leading).
  - **Dynamics**: the CC1 lane's **Show as Dynamics** writes it as pp to ff
    with hairpins, and MusicXML carries them.
  - **MusicXML written clean**: beat by beat, straight or triplets, as
    played nearer (**File > Clean Up MusicXML's Timing**, on).
  - **Edit > Runs**: scale runs, arpeggios and glissandi as one thing, kept
    to change later, through the song's scale, the chords, whole tone,
    pentatonic or chromatic.
  - **File > Track Presets**, **Track > Tidy by Name** (score order, a
    folder per section), **Track > Library Settings** (a library's map,
    delay and range, applied when its instrument is added, shared).
  - **File > Export Queue…**: exports kept with the song, done in one go;
    stems that add up to the mix exactly; seamless game loops.
  - **Transport > Record at Half Speed** and **Quick Sample Record**.
  - **Track > Load Instruments Only When Needed** and **Freeze Tracks When
    the Computer Is Busy**.
  - AI agents: `build_template`, `tidy_by_name`, `apply_library_settings`,
    `save_template`: a template rebuilt from a description of one.
- UAT: *Harmony Lane*, a song made with them (`docs/uat/2026-12-09`).
  Fixed from it (0169):
  - Fixed: settings kept between songs (note colours, chord tones, loading
    as needed, and the transient sensitivity and activity log switch from
    before) weren't read back when Kalibre started.
  - Fixed: the export queue's last message covered a warning (a mix that
    clipped); now it names it.
  - Changed: the queue's notation has every track with notes; Stems That
    Add Up leave out tracks with nothing in them; taking an export out of
    the queue says so, with Undo.
  - Changed: Duplicate Several Times makes Horn into Horn 1 beside Horn 2;
    Remember This Library's Settings… offers the instrument's name; a track
    waiting unloaded says "Unloaded until chosen"; revoicing leaves a
    melody's single notes alone.
- Docs: the user guide has pictures of everything new on 9 December: the
  harmony lane, revoicing, the note tools, Carry On, Add a Run…, recording
  at half speed, CC1 as dynamics, the library settings, track presets, Tidy
  by Name, a track waiting unloaded and a template an agent built (from the
  UAT, in the real app), beside the Run tool, the export queue, Keep Loaded
  and FX tracks (rendered).
- Changed: a song can have up to **5000 tracks** (was 1000). The arrangement
  and the mixer now work only on what's in sight, and an edit no longer
  searches every track again and again, so a song that size stays quick;
  a track no longer starts a thread of its own until it records, so big
  songs open and close quickly (on Windows, closing one took minutes)
  (0175).
- New: **Play Chords** in the top bar: choose clips or a range and play
  chords on a MIDI keyboard; each one replaces the next chord there, MIDI
  revoiced to it and audio transposed by its root, written on the harmony
  lane (0177).
- New: right-click a folder named for a family (Strings, Brass, Woodwinds…)
  and **Move the Strings Tracks Here** moves every track outside a folder
  of that family into it, in score order; the names are the Orchestration
  Helper's, abbreviations too, and Tidy by Name knows them as well (0176).
- Changed: Import DAWproject Tracks… puts tracks into the song's folders of
  the same name (Strings, Strings > Divisi) rather than making a second
  folder, so several imports fill one Strings folder (0174).
- New: **File > Import DAWproject Tracks…** adds another program's song's
  tracks, with their clips, plug-ins, sends and automation, to the song
  that's open, one undo step; Open a DAWproject… still opens one as a new
  song (0174).
- New: each **FX clip has its own automation** of its track's effects: what's
  drawn inside it goes with it when it's moved, copied or deleted (0173).
- Changed: a chosen run's round handles drag with the ordinary Select tool
  too (0173).
- New: **FX tracks** (Track > Add FX Track): their clips switch their audio
  effects on over the whole mix while they last, fading in and out with the
  clips' fades; overlapping clips crossfade (0172).
- New: the piano roll's **Run** tool (Control-right-click): drag a straight
  line for a run or glissando through the scale; drag its ends or its line
  to change it, click it for its settings (0171).
- New: **Keep Loaded**, an **L** on a track's header while loading or
  freezing as needed is on: lit, that track is never unloaded or frozen for
  you; kept with the song (0170).
- Changed: the export queue's window stays one size, its list scrolling,
  and its buttons stay where they are, dimmed when there's nothing to do
  (0170).
- Changed: the piano roll scrolls to show notes moved or added out of view
  (0170).
- New: `docs/research/ORCHESTRAL-DAW.md`, ideas from an orchestral DAW
  that could come to Kalibre, best fits first, and what its features page
  adds. Nothing in Kalibre changed.

## 4 December 2026

- New: **Audio Gen** (Add > Kalibre > Instruments; 0156): a drum machine of
  sixteen sounds, each an equation. **Generate** makes a loop from a
  number, any number of any sound can be changed, and a drum loop dropped
  on its window comes back as the equations closest to it. Notes 36 to 51
  play its sixteen pads; **Loop with Project** plays the loop with the
  song. Audio Gen 1.1 didn't load at all (a slip REAPER's language doesn't
  allow); 1.1.1, fixed in its repository first, does.

## 3 December 2026

- New: **Filter Drawer**, **EQ Drawer** and **Waveshape Drawer** (Add >
  Kalibre > Audio Effects; 0154): draw a filter, an EQ or a distortion as a
  curve, with Photoshop's tools, and hear it as you draw. EQ Drawer finds
  the bands that make your drawing.
- Changed: a JSFX's sliders above its window fold away (**Show Sliders**)
  when its window has its own controls for them, as the Drawers' do; the
  song remembers each device's choice; more than eight scroll.
- Changed: Audio Drawer and Legato Creator brought up to their latest
  commits (Audio Drawer's licence is now AGPL 3.0, as Kalibre's is).
- Fixed: a device moved into a window of its own (⧉) no longer makes its
  panel narrower, so clicking ⧉ again brings it back instead of pressing
  Random (the UAT; 0155).
- Fixed: a device just added is scrolled into view in the rack, not left
  off its right edge (the UAT; 0155).
- Changed: **Audio Drawer** 1.0.2 starts at Volume −10 dB, not 0 dB: one
  note of a drawn wave was too loud in a mix (the UAT).
- Changed: **EQ Drawer** 1.0.1 fits quick, rough drawings better: a band
  that hardly helps is taken back and the next goes where it matters. The
  UAT's quickly drawn smile: 7 bands within 0.7 dB, was 3 within 2.3 dB.
- Fixed: **EQ Drawer** 1.0.2: a tall, narrow bell costs something in the
  fit, as it was always meant to (a slip in its code made it cost nothing),
  so where a broader bell does nearly as well you get the broader one.
  (Kalibre's test of its bands asks for at least 3 from its drawing, not
  6: the Mac's drawing now needs 5.)
- UAT: a song made with all four Drawers and the Clip Launcher track, with
  its pictures, its mix and what it found (`docs/uat/2026-12-03`).

## 2 December 2026

- New: **Legato Creator** (Add > Kalibre; 0153): legato for a library
  without it, made from the library's own sound. **Legato Creator MIDI**
  goes before the instrument, **Legato Creator** after it; they find each
  other on the track.
- New: **Audio Drawer** (Add > Kalibre > Instruments; 0153): draw a sound
  with Photoshop's tools and play it from the keys.
- New: a JSFX's own settings, the sliders REAPER shows above its window,
  are shown above it in Kalibre too (Legato Creator's, Audio Drawer's
  Volume, Attack, Release and Loop).

- New: the **Clip Launcher track** (Track > Add Clip Launcher Track; 0152):
  its instrument is the Clip Launcher, which stays; audio effects go after
  it. The Clip Launcher is a grid of clips that
  loop in time with the song while it plays. Drag in samples, or clips from
  the arrangement (a MIDI clip is rendered to audio). Click a clip, a
  column's number or a row's letter to choose which play; Option-click a
  number or letter to play only it.
- New: a clip dragged down out of the arrangement can be dropped on what
  takes clips below (the Clip Launcher's slots); it stays where it was.
- Changed: **Random** in the rack is greyed for a device with no controls
  to set (the Clip Launcher).
- Changed: the Clip Launcher is **8 × 8**, always (it was four by four, with
  Add Column and Add Row). A name too long for its clip ends in "…"; rest
  the pointer on it to read it all.
- Changed: the Clip Launcher is a **kind of track** (Track > Add Clip
  Launcher Track), no longer a device under + Add > Kalibre. A launcher
  track isn't armed; the R button isn't on it.

## 30 November 2026

- Changed: Kalibre is numbered by its **build** (Build 372) instead of
  1.9.0: the number of the GitHub Actions run that made it, so About
  Kalibre and the Actions list say the same (0151). A release is a tag
  `build-372`.

## Early 1.9.0 (30 November 2026)

- New: **Random Shape** (Add > Kalibre > Modulators; 0150): a modulator with
  a shape made by chance, a new one each time you choose it: smooth waves,
  steps, ramps and holds. **Random Shape** in a modulator's name ▾ menu (or
  **New Random Shape** under Shape) rolls another; ⌘Z goes back to the last.
  Draw on it, smooth it or print it like any Drawn Wavetable.

## Early 1.8.0 (30 November 2026)

- New: **draw a modulator's curve with the mouse** (0149). Add > Kalibre >
  Modulators > **Drawn Wavetable**, then drag across its shape in the rack;
  Shift-drag draws a straight line. Each drag is one undo step. Its Shape
  button adds Smooth the Shape, Start Again from a Sine and Flat Line. The
  shape is shown bigger, to draw on.

## Early 1.7.0 (30 November 2026)

- New: **modulators under + Add > Kalibre > Modulators** (LFO, ADSR
  Envelope, ADR Envelope, Envelope Follower, Wavetable; 0148). Each appears
  at the left of the device rack: click its name to change its kind (what
  it moves is kept), click **Choose What It Moves** to add the last touched
  control or any control of the track's plug-ins, or to let one go. ⏻
  switches it off and on.
- Changed: a modulator's four knobs are two by two, bigger, each under its
  full name.
- New: **Print** on a modulator writes its movement into automation lanes
  over the chosen clip, then switches the modulator off so it isn't heard
  twice. One undo takes it back. (An Envelope Follower can't be printed.)
- Fixed: a modulator removed or switched off leaves its control where it
  sat before; it used to stay wherever the modulator last pushed it.

## Early 1.6.0 (29 November 2026)

- New: **AutoCC** as a device (Add > Kalibre, a MIDI effect; 0147). Put it
  before the instrument and play: while a key is held it plays CC1
  (dynamics), CC11 (expression), CC7 and CC21, and up to three CCs of your
  own, rising, holding and falling with each note, so both hands stay on the
  keys. AutoCC's own window and presets (Strings, Brass, Woodwinds), the very
  JSFX REAPER runs.
- Fixed: notes are named with middle C as **C3**, as your keyboard names it:
  the C3 key now shows C3 in the piano roll, the info line, the Sampler, the
  tuner, the drum pads and the Sounds tab (it showed C4; 0146).

## Early 1.5.4 (29 November 2026)

- Fixed: on the Mac, plug-ins in the rack shown smaller to fit (Model 77 at
  65%) were drawn full size and cut off. 1.5.3 hid and showed a plug-in's own
  view as it went out of and into view, and a plug-in shown again ignored
  being shrunk; that's undone. A plug-in out of view still isn't drawn: what
  holds it is hidden, as before.

## Early 1.5.3 (28 November 2026)

- On the Mac, a plug-in scrolled out of the rack's view, or in a rack that's
  hidden, now has its own window hidden too, so the plug-in knows it isn't
  seen and can stop drawing (it wasn't drawn on the screen before either).

## Early 1.5.2 (28 November 2026)

- Plug-in pictures are kept in memory only while they're on screen: folding a
  heading, searching, choosing another tab or shutting the browser lets go of
  them (0144).

## Early 1.5.1 (28 November 2026)

- Plug-in pictures are kept only as big as the browser shows them (600 by
  280 pixels at most, a tenth of the space or less); ones taken before
  shrink the first time they're shown (0143).

## Early 1.5.0 (28 November 2026)

- **Window Off**: an eye on every plug-in's header turns its window off, to
  save memory and the processor's time; it keeps playing. Off by default,
  kept with the song (0142).
- Less of the processor: with Use Every Core, the other cores rest instead
  of waiting busily when there's nothing to share out (one track's chain of
  plug-ins); very quiet sound (reverb and delay tails) no longer slows
  plug-ins down.
- Less memory: undo no longer keeps a copy of every plug-in's settings for
  each step; the browser keeps fewer, smaller plug-in pictures.

## Early 1.4.0 (26 November 2026)

- In the arrangement, as in Ableton Live: drag a clip by its **name bar**
  (the darker strip along its top) to move it; drag lower in it to mark a
  time range. In the empty part of a track, drag from the top half for a
  box that chooses every clip it touches, or from the bottom half for a
  time range. A click in empty space still puts the cursor there.
- **Join** (right-click a clip, Edit > Join, or ⌘J): the chosen clips on
  each track become one, on several tracks at once, one undo step. It
  replaces Consolidate the Chosen Clips.

## Early 1.3.2 (26 November 2026)

- Fixed: on Windows and Linux, Kalibre's network MIDI session said yes to a
  computer joining before it counted it, so for a moment the Studio window
  could say nobody was connected (found by a test on Windows).

## Early 1.3.1 (26 November 2026)

- Fixed: Kalibre could quit unexpectedly while taking plug-ins' pictures on
  the Mac. Each plug-in is now let go of two seconds after its window has
  closed, as everywhere else in Kalibre (0140).
- When a plug-in has put its own crash handling in Kalibre's place, so
  Kalibre wrote no crash report, the next start brings in macOS's report
  instead, and says which plug-in's picture was being taken.

## Early 1.3.0 (26 November 2026)

- Kalibre for Linux (0139): **Kalibre-Linux.tar.gz** beside the Mac's and
  Windows' downloads, with an installer for the applications menu. VST3,
  LV2, CLAP and LADSPA plug-ins; JACK and ALSA; Linux's keys and words.
  On the Mac and Windows nothing changes.

## Early 1.2.0 (26 November 2026)

- Plug-in pictures (0138): each plug-in can have a picture of its window,
  shown under its name in the browser's Plug-ins tab. The Plug-in Manager's
  **Take Pictures** opens each plug-in in turn, takes its picture and closes
  it; the camera button on a plug-in's panel takes a new one. **Pictures**,
  beside Scan, hides them. Kept in Kalibre's library, Plug-in Pictures.
- The Plug-ins tab's headings (MIDI Effects, Instruments, Audio Effects)
  fold away when clicked, and Kalibre remembers which.

## Early 1.1.0 (25 November 2026)

- The Mac and Windows versions are one: `main` holds both, and every build
  makes the Mac's .dmg and Windows' .zip from the same code (0137). On the
  Mac nothing changes. On Windows, About Kalibre is in the Help menu.

## Early 1.0.0 (25 November 2026)

Kalibre is the musician's main DAW from here. Everything up to now, as
`docs/FEATURES.md` lists it, including, from the last days:

- The full UAT: every device and every part of Kalibre used to make a song,
  and every finding fixed or answered (0133, 0134).
- Kalibre's own devices in every slot that takes a plug-in.
- The activity log beside each song, for record labels (0135).
- View > Text Size from 50% to 200%.
- Random's drums on Kalibre Drums; Shift-Random's tracks never share a name;
  Steps' Random in the track's octave.
- About Kalibre, saying the version (0136).
