# Kalibre User Guide

Everything Kalibre does, where to find it, and every key and click.

Kalibre is a music program for Apple silicon Macs, Windows PCs
([On Windows](#on-windows)) and Linux ([On Linux](#on-linux)). Everything happens in one
window: your tracks at the top, and under them the **lower zone**, where your
plug-ins, editors and mixer sit side by side. Only settings (the Plug-in
Manager, the Articulation Manager) get windows of their own.

> On the Mac, menus are in the menu bar at the top of the screen. Key commands
> are written as on the Mac: ⌘ is Command, ⇧ Shift, ⌥ Option, ⌃ Control.
> Every key can be changed: **Help > Keys**. On Windows, read ⌘ as Ctrl and
> ⌥ as Alt: [On Windows](#on-windows) has every difference.

**Contents**

1. [Getting Started](#1-getting-started)
2. [The Window](#2-the-window)
3. [The Top Bar and the Transport](#3-the-top-bar-and-the-transport)
4. [Tracks](#4-tracks)
5. [Clips and the Arrangement](#5-clips-and-the-arrangement)
6. [The Toolbox](#6-the-toolbox)
7. [Writing Notes: the Editors](#7-writing-notes-the-editors)
8. [Plug-ins and Devices](#8-plug-ins-and-devices)
9. [Kalibre's Own Devices](#9-kalibres-own-devices)
10. [The Mixer](#10-the-mixer)
11. [Recording](#11-recording)
12. [Automation and Modulation](#12-automation-and-modulation)
13. [Audio Editing](#13-audio-editing)
14. [Meters and Video](#14-meters-and-video)
15. [The Browser](#15-the-browser)
16. [Orchestral Tools](#16-orchestral-tools)
17. [Songs, Files, Import and Export](#17-songs-files-import-and-export)
18. [Sync, Control Surfaces and Scripts](#18-sync-control-surfaces-and-scripts)
19. [Every Menu, Item by Item](#19-every-menu-item-by-item)
20. [Every Key Command](#20-every-key-command)
21. [Every Mouse Gesture](#21-every-mouse-gesture)
22. [When Something Goes Wrong](#22-when-something-goes-wrong)

---

## 1. Getting Started

### Installing

1. On GitHub, open **[Releases](https://github.com/KallumS/Kalibre/releases)**
   and download **Kalibre-macOS.dmg** from the newest one. (Between
   releases, the newest green **Actions > Build** run has **Kalibre-macOS**
   among its Artifacts.)
2. Open the `.dmg` and drag **Kalibre** onto **Applications**.
3. The first time, **right-click Kalibre > Open** (it isn't signed with an
   Apple Developer ID yet). After that it opens normally.

On Windows: download **Kalibre-Windows.zip** from the same release, unzip
it, keep **Kalibre.exe** and its **Scripts** folder together, and
double-click Kalibre.exe ([On Windows](#on-windows)).

On Linux: download **Kalibre-Linux.tar.gz**, unpack it, and run
`./install.sh` in the Kalibre folder to put it in your applications menu
([On Linux](#on-linux)).

### The Start Screen

![The Start Screen](guide/start-screen.png)

What Kalibre opens with:

- **New Project…** asks where to save the project, then opens it, empty.
- **Open…** opens a project from any folder.
- **Recent Projects**: the ten last worked on. Click one to open it.
- **Templates**: click one to start from it; it asks where to save first.
- **Close** (or Esc) leaves an empty project, not saved anywhere yet.
- A newer Kalibre on the Releases page is said at the top right, with **View
  Release…** to open its page. Nothing is downloaded by itself.

Untick **Show at Start** to open straight into an empty project. **File > Start
Screen** shows it at any time. A song, a MIDI file or a DAWproject
opened from the Finder skips it; the last two open as a new song.

### The first few minutes

1. **Choose your audio interface.** Kalibre > Audio and MIDI Settings… (⌘,)
   opens the browser's **Audio** tab: the interface, sample rate and buffer
   size. The sample rates listed are the ones your interface can run at:
   up to 192 kHz on one that offers it (the Mac's own speakers stop lower).
   Kalibre plays, records and exports at the rate chosen. Every MIDI
   keyboard is listened to without setting anything up.
2. **Choose your sound folders.** Kalibre asks which folders hold your
   samples and MIDI files (only those are looked through): click **Choose
   Folders…**. They appear in the browser's **Sounds** tab
   ([Section 14](#the-sounds-tab)). Change them any time in **Kalibre >
   Library Folders…**.
3. **Find your plug-ins.** Kalibre > Plug-in Manager… > **Scan for New
   Plug-ins**. Each plug-in is opened in a separate helper, so one that
   crashes is turned off, with the reason, and the scan carries on. It's only
   needed once, and again after you install new ones.
4. **Make a track.** ⌘T, or right-click under the tracks > Add Track.
5. **Give it an instrument.** Choose the track, press **D** for Devices, click
   **+ Add** and pick one: your own plug-ins, or Kalibre Synth from Add >
   Kalibre.
6. **Write some notes.** Double-click the track's lane for a one-bar MIDI
   clip, press **E** for the Editor, and click in the piano roll to add notes.
7. **Play.** Space plays and stops; Return goes back to the start. They do
   wherever you clicked last, a plug-in's window too; only a button you
   moved to with Tab takes Space as a press.
8. **Save.** ⌘S. A song is a `.kalibre` file in its own folder, with its
   audio in an **Audio** folder beside it.

### On Windows

Kalibre on Windows is the same program, with Windows' keys and words
(decision 0129). Download **Kalibre-Windows** from a build's Artifacts, unzip
it anywhere, keep **Kalibre.exe** and its **Scripts** folder together, and
double-click Kalibre.exe. The first time, Windows may say it protected your
PC (Kalibre isn't signed yet): **More info > Run anyway**.

| On the Mac | On Windows |
| --- | --- |
| ⌘ (Command), as in ⌘S, ⌘Z | **Ctrl**, as in Ctrl+S, Ctrl+Z |
| ⌥ (Option), as in Option-click, Option-drag | **Alt**, as in Alt+click, Alt+drag |
| ⇧⌘Z Redo | **Ctrl+Shift+Z**, or Windows' own **Ctrl+Y** |
| Return (go to the start) | **Enter** |
| Delete (⌫) | **Backspace**, or **Delete** |
| The **Kalibre** menu (Audio and MIDI Settings, Plug-in Manager, Library Folders) | **File > Settings** |
| Kalibre > About Kalibre (the build) | **Help > About Kalibre** |
| Kalibre > Quit (⌘Q) | **File > Exit** (Alt+F4) |
| Menus in the Mac's menu bar | Menus along the top of Kalibre's window |
| Show in Finder | **Show in File Explorer** |
| The Trash | **The Recycle Bin** |
| Control-right-click for the toolbox | **Ctrl+right-click** |
| AU, VST3 and CLAP plug-ins | **VST3 and CLAP** (AU is the Mac's alone); ARA (Melodyne) through VST3 |
| The Mac's network MIDI session | **Kalibre's own**, the same to an iPad or a Mac |

Every tip, menu and message in Kalibre says Windows' words on Windows, and
Help > Keys lists every key as Windows writes it.

- **Video**: the Video tab shows the picture, drawn by Windows; a video's
  AAC sound is read through Windows Media. A film Windows itself can't play
  (Windows Media Player can't) shows no picture here either.
- **Melodyne and other ARA plug-ins** work as on the Mac (their VST3).
- **Network MIDI**: File > Studio > **Network MIDI** starts Kalibre's own
  session, called "Kalibre on" and your PC's name. On a Mac, open Audio MIDI
  Setup > Window > Show MIDI Studio > Network: it's listed under Directory;
  choose it and click **Connect**. On an iPad, connect from the app's network
  MIDI. What they play comes in; for them to follow Kalibre's clock, tick
  **Network Session (Kalibre)** under Send Clock To. The Studio window says
  how many are connected. If it isn't listed, add it by your PC's address
  and port 5004.
- **Plug-in windows in the rack** are cut to their panel, as on the Mac.
  Windows can't shrink another program's window as the Mac does, so a VST3
  that can draw itself smaller (most new ones) is asked to; one that can't
  shows the part that fits. Its own window (the ⧉ button) shows it all.
- **Text size**: **Ctrl+=** bigger, **Ctrl+-** smaller, **Ctrl+0** back to
  100%, through the same sizes from 50% to 200%.
- **The activity log** is written beside the song as on the Mac, "<Song>
  Activity Log.txt", in Notepad's plain text; its times are the PC's clock
  and time zone. File > Keep an Activity Log turns it off, as on the Mac.
- Your settings, scripts and crash reports are in `%APPDATA%\Kalibre`.

### On Linux

Kalibre on Linux is the same program again (decision 0139), for 64-bit
Intel and AMD computers with Ubuntu 22.04 or later, Debian 12, Fedora 37 or
later, or a Linux of the same age. Download **Kalibre-Linux.tar.gz** from a
release (or a build's Artifacts, **Kalibre-Linux**), unpack it anywhere
(`tar xzf Kalibre-Linux.tar.gz`), and in the Kalibre folder run
`./install.sh`: Kalibre is then in your applications menu and opens
`.kalibre` songs, and `kalibre` starts it in a terminal. Nothing is written
outside your home folder; `./install.sh --remove` takes it out of the menu
again. Or just run `./Kalibre` from the folder.

Its keys and words are Windows' (Ctrl, Alt, Enter, File > Settings, Help >
About Kalibre), with these of its own:

| On the Mac | On Linux |
| --- | --- |
| Kalibre > Quit (⌘Q) | **File > Quit** (Ctrl+Q) |
| Show in Finder | **Show in File Manager** (Files, Dolphin, Thunar: whichever yours is) |
| AU, VST3 and CLAP plug-ins | **VST3, LV2, CLAP and LADSPA** |
| Core Audio | **JACK** (or PipeWire's JACK) for the lowest delay, or **ALSA** |
| The Mac's network MIDI session | **Kalibre's own**, the same to an iPad or a Mac (not announced: add it on the Mac by the computer's address and port 5004) |

- **Plug-ins** are found in ~/.vst3, /usr/lib/vst3 and /usr/local/lib/vst3
  (VST3); ~/.lv2, /usr/lib/lv2 and /usr/local/lib/lv2 (LV2); ~/.clap and
  /usr/lib/clap (CLAP); /usr/lib/ladspa (LADSPA, which has no windows of
  its own: Kalibre shows its controls).
- **Plug-in windows in the rack** are cut to their panel: Linux can't
  shrink a plug-in's window, so in a short zone you see the part that fits.
  Make the zone taller, or click ⧉ for its own window, to see it all.
- **Audio**: in the browser's Audio tab choose **JACK** (start JACK first,
  or install PipeWire's JACK, `pipewire-jack` on Ubuntu) or **ALSA**. MIDI
  keyboards come through ALSA.
- **Video**: the Video tab can't show a film's picture on Linux, and a
  film's own sound (AAC, in an .mp4 or .mov) can't be read: bring its sound
  in as a WAV instead.
- **Melodyne and other ARA plug-ins** aren't made for Linux.
- Your settings, plug-in list, pictures, scripts and crash reports are in
  `~/.config/Kalibre`.

---

## 2. The Window

![The whole window: the top bar, tracks with the chord lane, the device rack in the lower zone, and the transport along the bottom](guide/window.png)

From top to bottom:

| Part | What it is |
| --- | --- |
| **Top bar** | The song's position, tempo, time signature, grid, scale, chord, a timer, Follow, CPU and delay. [Section 3](#3-the-top-bar-and-the-transport). |
| **The message line** | Under the top bar: what just happened (with **Undo** beside it), then what's chosen, or what the pointer is over: a note's pitch, velocity and length, a clip's length and notes. |
| **The ruler** | Bars and beats. Click the upper half to move the cursor; drag along the lower half to draw the loop range. Double-click it to add a marker. |
| **Lanes under the ruler** | The **Sections** lane, the **Chord** lane and the **Tempo** lane, each shown or hidden from the View menu. |
| **Track headers** | On the left: each track's name, version, I/O, M (mute), S (solo) and arm buttons. [Section 4](#4-tracks). |
| **The arrangement** | The clips, along the timeline. [Section 5](#5-clips-and-the-arrangement). |
| **The lower zone** | Under the tracks, with tabs: **Devices** (D), **Editor** (E), **Mixer** (X), **Meters** (Y), and **Video** when the song has a video. Drag the dots on its top edge to make it taller or shorter; drag it past its shortest and it shuts, leaving a thin bar along the bottom: drag the bar up (or click it) to open it again. Asking for one of its tabs (D, E, X, Y) opens it too, as does View > Lower Zone. |
| **The browser** | On the left: plug-ins, presets, sounds (your samples and MIDI) and audio settings. Drag its right edge to make it wider or narrower; drag it past its narrowest and it shuts, leaving a thin bar at the window's left edge: drag the bar (or click it) to open it again. ⌘B shows and hides it too. [Section 14](#15-the-browser). |
| **The transport** | Along the very bottom, in the middle: **⏮ Go to Start**, **▶ Play**, **● Record**, **Loop**, **Punch**, **Click** and **Count-in**. [Section 3](#the-transport-along-the-bottom). |

### Shutting the browser and the lower zone

Both shut the same way, to give the tracks the room:

- **Drag** the browser's right edge left, or the lower zone's top edge down,
  past its smallest size, and it shuts. A thin bar with three dots is left at
  the window's left edge, or along its bottom.
- **Drag the bar** right, or up, to open it again, following the pointer; or
  **click** the bar, and it opens as it was.
- **Double-click the three dots** (on the bar, or on the edge while it's
  open) to open it at its first size: 320 points wide, or tall. The way back
  after dragging it too far.
- ⌘B shows and hides the browser; **View > Lower Zone** the lower zone (give
  it a key in Help > Keys). Pressing D, E, X or Y, or anything that asks
  for one of the zone's tabs, opens the zone on that tab.

![Both shut: the bar at the left and the bar along the bottom](guide/lower-zone-shut.png)

### Choosing things

Choosing works the same way for tracks (in the arrangement and the mixer),
their buttons, clips, notes and the Plug-in Manager's list:

| Click | Does |
| --- | --- |
| Click | Chooses just this one. |
| **Shift**-click | Chooses everything from the last one clicked to this one. |
| **⌥ Option**-click | Adds this one. |
| **⇧⌥ Shift-Option**-click | Takes this one out. |
| **⌘ Command**-click | Adds this one, or takes it out. |
| **Esc** | Lets go of everything chosen. |

Clips can also be chosen with a box: drag from the top half of an empty part
of a track, across the clips you want (Shift adds them to what's chosen).
See [Editing clips with the mouse](#editing-clips-with-the-mouse).

### Text size

**View > Text Size**: 50%, 75%, 90%, 100%, 110%, 125%, 150% or 200%. ⌘=
goes to the next size bigger, ⌘- the next smaller, ⌘0 back to 100%.
Everything grows or shrinks with it: below 100% more of the song fits in the
window. The track names keep room enough to read, however small.

![The window at 200% text, with the tempo lane shown](guide/text-200.png)
![The window at 75% text](guide/text-75.png)
![The window at 50% text: more of the song in the window](guide/text-50.png)

### Themes

**View > Theme Manager…** has every theme, each a small picture of Kalibre in its
colours. Click one to use it at once, or go through them with the arrow keys. The one in use has a
ring and a tick, and is kept for next time.

![The Theme Manager](guide/theme-manager.png)

There are twenty. Kalibre starts with Midnight Yellow; Silver Lagoon, Pebble Lemon, Chalk
Apricot, Concrete Green and Linen Meadow are light, with dark words, and
the others dark. Every word stays easy to read in all of them. Kalibre's own devices
follow the theme too, the family's JSFX and tools included (Reverberator, the Drawers, Midi Catalogue,
Orchestration Helper...): their grounds and words take the theme's, light in
a light theme, and what's chosen in them the theme's accent (0198, 0205). A
device in a window of its own changes at once too, and so does DAW Battle
Pass, whose coins stay gold.

![Every theme: the arrangement and the piano roll in each](guide/themes.png)

#### A theme of your own

1. Use the theme nearest to what you want, then click **New Theme…**.
2. Give it a name.
3. Click a part of Kalibre on the left, such as **Window**, **Editors**, **Buttons**, **Highlight**
   (whatever is on or chosen) or **Text**.
4. Drag in the square for the shade and along the strip for the hue, or type a colour's **Code** (`#23272E`).
   The preview follows; let go, and all of Kalibre does. With the keyboard, the arrow keys move the shade,
   and with Shift the hue.
5. Click **Save**. **Cancel**, or Esc, puts everything back.

![The Theme Creator](guide/theme-creator.png)

Your themes are at the top of the Theme Manager, under **Your Themes**. Double-click one, or
choose it and click **Edit…**, to change it; **Delete…** takes it away. Kalibre's own can't be
changed, so New Theme… makes a copy to change instead.

Where words would be hard to read on the colours you pick, Kalibre moves the shades until they
aren't. Each theme is a small file in the **Themes** folder beside Kalibre's settings
(on a Mac, `~/Library/Application Support/Kalibre/Themes`). Copy one to the same folder on another computer,
and it's there when Kalibre is next opened.

### Workspaces

**View > Workspaces > Save This Layout as a Workspace…** remembers the
browser, the lower zone's tab and height, the editor, the lanes, Follow, the
zoom and the text size, by name. Choose it from the same menu to bring the
layout back; **Delete a Workspace** removes one.

---

## 3. The Top Bar and the Transport

### The transport, along the bottom

The buttons that start and stop the song are in a bar along the very bottom
of the window, in the middle, under the lower zone:

| Button | What it does |
| --- | --- |
| **⏮ Go to Start** | The cursor to the start (Return). |
| **⏭ Go to End** | The cursor to where the last clip on the timeline ends (End). |
| **■ Stop** | Stops, and goes back to the start of the song (Home). |
| **▶ Play** | Space. Playing starts from the cursor; lit while it plays. Click it (or Space) again to stop and go back to where playing began. |
| **● Record** | R. Records on armed tracks ([Section 11](#11-recording)). A red ring while recording. |
| **Loop** | L. Plays the loop range round and round. Draw the range in the lower half of the ruler. |
| **Punch** | Records only inside the punch range (Transport > Set the Punch Range to the Loop). |
| **Click** | The metronome. Its subdivisions are in Transport > Metronome Clicks. |
| **Count-in** | A bar of clicks before recording starts. |

![The transport: Go to Start, Go to End, Stop, Play, Record; Loop, Punch, Click, Count-in](guide/transport.png)

Right-click the transport for the same menu as the top bar's: Loop, Punch,
Click and Count-in can be hidden there. In a small window with large text,
those that don't fit are hidden from the right; they're in the Transport menu
still.

### The top bar

From left to right:

| Item | What it does |
| --- | --- |
| **Position** | Where the playhead is. Click to switch between bars and beats, minutes, samples and timecode. |
| **Tempo** | Drag up or down to change it, or double-click to type it. With tempo changes in the song it reads "Tempo (changes)": draw them in the Tempo lane (View > Tempo Lane). |
| **Tap** | Tap it in time to set the tempo. |
| **Time** | The time signature. Double-click to change it from the bar the cursor is in. |
| **Grid** | The arrangement's grid (1/1 to 1/64, with triplets): what clips, the cursor and the loop snap to. Click to choose, or turn **Snap to the Grid** off. The editors have their own grid, in the lower zone. |
| **Scale** | The song's key and scale. Its notes are shaded in the piano roll (View > Shade the Scale in the Piano Roll) and chords are spelt for it. Click for **Root** and **Scale**, **Find the Scale** (from the song's MIDI and audio clips), or **Random Scale** (any root and any scale but the one it is; one undo step). |
| **Chord** | The chord you're playing on a MIDI keyboard, named as you play. |
| **Making Music** | How long you've worked on this song. It counts while you edit, play, record, play a MIDI keyboard, press a key or move the mouse in Kalibre, and pauses after 3 minutes with nothing happening (8 minutes while the song plays); it then says **Paused**, and starts again with the next thing you do. The mouse counts only while Kalibre is the app in front: moving it in Safari doesn't. Right-click > **Pause the Timer After** chooses 1, 2, 3, 5, 10 or 15 minutes. Saved with the song. |
| **Play Chords** | Click (it lights), then play chords on a MIDI keyboard: each chord you play and let go replaces the chord at the cursor in the chosen clips, or the Range tool's range, and the cursor moves on to the next. [Playing chords in](#playing-chords-in). Click again to stop. |
| **Follow** | Click: the view scrolls to keep the playhead in sight. **Shift**-click: it turns the page instead, when the playhead reaches the right edge ("Follow: Page"). |
| **CPU** | How busy the audio is: the highest in the last 2 seconds. Right-click > **Change the CPU Reading** for every 1 or 5 seconds. The mixer shows each track's share. Plug-ins with nothing to play rest, so it falls about ten seconds after the sound stops (half a minute for some), and they wake in the same instant a note, a sound or a knob reaches them. One with its window open doesn't rest. |
| **Delay** | The plug-ins' total latency. Every track is lined up by this much (plug-in delay compensation). |
| **1 2** | Song versions: the whole song twice. The lit one plays. [Below](#song-versions). |
| **Random** | At the very right: a whole new song by chance, ready to play; **Shift-click** adds random tracks to this song instead. [Below](#the-random-button). |

**Right-click the top bar** (or the transport) to hide any of these: **Show
in the Bar** lists them with ticks; **Show Everything** brings them all back.

### Song versions

The **1** and **2** buttons left of Random hold two versions of the whole
song: try a different arrangement, mix or sound, and switch back and forth.

- **Click 2** the first time to make version 2: a copy of version 1, chosen,
  ready to change. Until then the 2 is in a quieter grey.
- **Click 1 or 2** to play that version. Each has its own tracks, clips,
  plug-ins and their settings, mix, automation, tempo, markers and key. The
  song's name, its details and the Making Music timer are shared.
- The version **not playing costs almost nothing**: its plug-ins are
  unloaded and its audio let go of, as with a frozen track. Choosing it loads
  them again exactly as they were, which takes a moment with big sample
  libraries. If the song was playing, it carries on from where it was.
- Choosing a version is **one undo step**. A knob turned in a plug-in since
  is kept in its version.
- **Right-click 1 or 2** for **Delete Song Version** (deleting the one
  playing plays the other, as version 1). Both versions are saved in the
  song.

![Song version 2 made and playing; the message line says what happened](guide/song-versions.png)

### The Random button

**Shift-click Random** to keep this song and add random tracks to it, in its
key and at its tempo, as one undo step. A track it adds never takes a name
the song already has: beside your **Drums** it's **Drums 2**.

**Random** (also **File > New Random Song**) makes a new song by chance, to
start from. If the song you have has changes, it asks to save it first.
Then:

- **4 to 8 tracks**, eight bars long and looped, at a random tempo and key.
- **Music from the family's engines**: Good Idea writes the drums and a lead
  tune; Midi Suggester writes chords and a bass under the tune, and sometimes
  a counter-melody over the chords, or a pad an octave up.
- **A random instrument on each**: your scanned plug-ins (all of them but those
  turned off in the Plug-in Manager, and ones that measure rather than sound:
  analysers, meters, tuners), Kalibre Synth, Trombolese,
  Reese Basser, or Kalibre Sampler playing one of your sounds. The drums are
  **Kalibre Drums**, each pad given a drum hit of its kind from your Sounds
  folders (a kick for the kick, a snare for the snare), played by the drum
  clip; with no drum hits in your folders, they go to an instrument that
  plays drums (by its name).
- **Loops from your sounds** (the Sounds tab's folders), now and then: ones
  whose tempo is known, stretched to the song's.
- **Effects by chance**: none, one or two a track, 8 at most in all, and now
  and then a MIDI effect (2 at most), so it plays without overloading the
  Mac.
- A rough mix: drums and bass forward, the rest under and spread a little.

The message line says what it made ("6 tracks at 103 BPM in A Mixolydian, A
E A D E A"). Press Space to hear it; click Random again for another. Like
File > New, it's a new song: there's nothing to undo back to (that's why it
asks to save first). Its activity log starts by saying it's a random song.

![A random song: six tracks, mixed](guide/random-song.png)

---

## 4. Tracks

### Kinds of track

| Kind | What it is | How to add |
| --- | --- | --- |
| **Track** | Holds audio and MIDI clips, on the same track. | ⌘T, Track > Add Track |
| **Folder** | Holds other tracks (and other folders) and sums them, with plug-ins of its own. | ⇧⌘T, Track > Add Folder |
| **Return** | Takes sends from other tracks (reverbs, delays). | Track > Add Return |
| **Summing Track** | Armed, it records the master as it plays, from where recording starts. | Track > Add Summing Track |
| **Cue Track** | After the master: its plug-ins, pan and mono are heard but never exported. One per song. | Track > Add Cue Track |
| **Clip Launcher Track** | Plays the Clip Launcher, a grid of clips that loop in time with the song: its instrument, which can't be changed; audio effects go after it. [Section 9](#clip-launcher). | Track > Add Clip Launcher Track |
| **FX Track** | Its clips switch its audio effects on over the whole mix while they last, fading in and out. [Below](#fx-tracks). | Track > Add FX Track |
| **Master** | Where everything ends. Always there. | |

You can have up to 5000 tracks. Right-click in the empty space under the
tracks to add any kind.

### FX tracks

An FX track puts its effects on the whole song, only where you want them: a
reverb wash over the last bar of a chorus, a filter for the breakdown, a
stutter on one beat.

1. **Track > Add FX Track**. The Devices tab opens: add audio effects to it
   as to any track (**+ Add**). Instruments and MIDI effects can't go on it.
2. **Double-click its lane** for a clip a bar long. Move it and stretch it
   as any clip. While it plays, everything going to the master plays
   through the FX track's effects; outside its clips the mix is exactly as
   it was.
3. **Fade the effects in and out**: drag the small square at a clip's top
   left corner to the right for a fade in, the one at its top right to the
   left for a fade out. The mix crossfades from itself into the effects and
   back. A clip without fades still eases in and out over 3 ms, so it
   doesn't click.
4. **Crossfades**: overlap two clips on one FX track, the first fading out
   as the second fades in, and the effects stay on throughout. Two FX
   tracks with clips that overlap play one after the other: both effects at
   once, each fading as its clips say.

5. **Each clip its own automation**: automate the FX track's effects as on
   any track (move a knob, or **Automation** for a lane), and what you draw
   inside a clip is that clip's. Move the clip, copy it or duplicate it and
   its automation goes with it; delete it and its automation goes too.
   Trimming a clip leaves the automation where it is in time. Each clip says
   what it automates (**Automated: Mix**).

![An FX track: Reverberator over the mix for two clips that crossfade, each with its own automation of the reverb's Mix](guide/fx-track.png)

- The FX track's **fader** sets how loud its effects are; **mute** switches
  them off (the mix plays as it was), and so does muting a clip. Soloing
  another track doesn't silence it.
- FX tracks are on the master, before the master's own effects, in the
  order they're in the song. Nothing is routed or sent to one, and nothing
  records into one; it can't be frozen.
- A clip's effects follow the sound they're on: an effect that delays the
  sound is lined up with the dry mix it's blended with.
- Exports have them, as they're heard. In **Stems That Add Up**, they're
  part of **The Rest**.

### The track header

| Button | Click | Notes |
| --- | --- | --- |
| **Name** | Double-click to rename. | |
| **▾** (folders) | Fold the folder shut or open. | |
| **v1** (version) | The track's versions: choose one, or make a new one. | Up to four. |
| **I/O** | Where the track listens and where it plays to (below). | |
| **M** | Mute. | Also M on the keyboard, for the chosen tracks. |
| **S** | Solo. | Also S on the keyboard. |
| **R** (arm) | Click: arm for audio (red). Right-click: for MIDI (blue). Shift-click: both. Shift-right-click: MIDI as it comes in, before any plug-in ("In"). The same again disarms. | [Section 11](#11-recording). Not on Clip Launcher or FX tracks. |
| **L** (Keep Loaded) | Lit: the track's plug-ins are never unloaded or frozen for you. | Only while **Load Instruments Only When Needed** or **Freeze Tracks When the Computer Is Busy** is on, on tracks they could act on ([Loading and freezing as needed](#loading-and-freezing-as-needed)). |

**⌥ Option-click** any header button to add the track to the choice instead
of pressing the button.

**Drag the headers' right edge** to make them wider, for long names, or
narrower. Double-click it for the standard width. It's kept for next time.

### The I/O button

One menu for everything going in and out, each choice ticked:

- **Audio In**: None, a stereo pair of inputs, or one input (Mono).
- **MIDI In**: Every Keyboard, None, or one port.
- **MIDI Channel**: Every, or one of 1 to 16; **MPE (a Channel for Each
  Note)** for MPE controllers, each note with its own bend, pressure and
  slide. A CLAP or VST3 with note expression of its own is told note by note,
  with nothing to switch on in it; one that takes MPE instead may need MPE
  switched on in its own settings.
- **Monitor Input**: Auto (while armed), On or Off.
- **Out**: Its Folder, The Master, or a hardware output.
- **Send To**: a send to a return (add a return first), from every chosen track.

### The track menu (right-click a header)

| Item | Does |
| --- | --- |
| **New Version** | A new version of the track: its own clips and its own plug-ins. |
| **Show Takes / Hide Takes** | The lanes of recorded takes, for comping ([Section 11](#comping-takes)). |
| **Add Track, Folder, Return, Summing Track, Clip Launcher Track, FX Track, Cue Track** | A new track under this one. |
| **Put in a Folder / Take Out of Its Folder** | |
| **Rename…** | |
| **Colour** | The track's colour: sixteen to choose from. |
| **Track Delay…** | In milliseconds; negative plays the track early, for sounds that are slow to start (-125 ms for a slow string library). |
| **Automation** | The track's mode: Off, Read, Touch, Latch, Write or Trim ([Section 12](#12-automation-and-modulation)). |
| **Articulation Map** | Which articulation map the track's notes use ([Section 15](#16-orchestral-tools)). |
| **Group** | Tracks in a group move together: volume, pan, mute, solo and arm. |
| **Freeze / Unfreeze** | Freeze renders the track quietly, without reloading anything else, and unloads its plug-ins, keeping their settings. What rings on after the last clip is in it whole (30 seconds at most). Unfreeze deletes the render and loads them back as they were. A frozen track says **Frozen** under its name. |
| **Lock** | Its clips can't be moved or edited. |
| **Duplicate**, **Delete** | |

### Versions

A track can have up to four versions, each with its own clips and its own
plug-ins: try a part two ways and switch between them. The version button on
the header (and the 1 to 4 buttons on the mixer strip) chooses which plays.
Shift-click a version number in the mixer to switch every chosen track at
once. The versions not playing have their plug-ins unloaded, so they cost
nothing, and come back exactly as they were when chosen (a moment's wait
with big sample libraries). For two versions of the whole song, see [Song
versions](#song-versions).

### Folders

Drag a track onto a folder to put it in. A folder sums its tracks and can
have its own plug-ins; muting it silences everything inside. Folders can sit
inside folders. A folded folder shows where its tracks have clips.

---

## 5. Clips and the Arrangement

### Moving around

| Do | To |
| --- | --- |
| Scroll | Move up and down the tracks. |
| **Shift**-scroll, or scroll sideways | Move along the song. |
| **⌘**-scroll, or pinch | Zoom in and out, around the pointer. |
| **F** | Zoom to fit the whole song. |
| The Hand and Zoom tools | [Section 6](#6-the-toolbox). |

Clips are solid, and wear their track's colour. The ones you've selected are a
little see-through (20%), so the bar lines show through them, as while you drag one. A new track is given one of fifteen at random; to
change it, right-click the track > **Colour** (sixteen, with the grey). Its notes
in the lower zone wear it too, hits in Drums, Steps and the Euclidean sequencer among them.
In a dark theme the colours are lighter, and notes, waveforms and note names on them
are black; in a light theme they're deeper, and what's on them is white. A track
keeps its colour's place in the sixteen when you change theme.

### Making clips

- **Double-click** an empty part of a track's lane: a new one-bar MIDI clip.
- **Drag files** in from the Finder or the browser's Sounds tab: audio and
  MIDI files go where you drop them. Several files go on new tracks. A MIDI
  clip is whole bars long counted from where it goes (a four-bar file on
  beat 3 is four bars), so its copies land on the beat too.
- **File > Import… > Audio or MIDI…** (⌘I): onto the chosen track, at the
  cursor.
- Right-click an empty lane: **New MIDI Clip Here**, **Capture MIDI Here**,
  **Import Audio Here, Split at Transients…** (a sample as a clip for each of
  its hits, side by side, one undo step), **Paste Here**.

**Splitting at transients** (a clip's Split at Transients…, Import Audio
Here, Split at Transients…, the Sounds tab's Put on the Chosen Track, Split
at Transients…) asks how readily a hit is found: **Sensitivity**. Higher
finds more hits, the quiet ones too; lower, only the strongest. As you drag
it, it says how many clips it will make. **Split** splits; your choice is
kept for next time, and the Sample Editor's hit marks and Quantise Audio to
the Grid follow it. (Kalibre Sampler's Slices have their own, **Slice
Sensitivity**.) A sound already playing at the very start counts as a hit.
When the first hit comes after the start, what comes before it is a clip of
its own, and the message says so: "4 clips: one for each of the 3 hits, and
one for what comes before the first".

![Split at Transients: Sensitivity, and how many clips it makes](guide/split-at-transients.png)

### Editing clips with the mouse

Clips work as in Ableton Live (decision 0141): the **name bar** along a
clip's top moves it; lower in the clip, a drag marks a stretch of time.

![A clip's name bar, the darker strip with its name: drag it to move the clip](guide/clip-name-bar.png)

| Do | To |
| --- | --- |
| Click | Choose it (Shift, Option and Command as in [Choosing things](#choosing-things)). |
| Drag its **name bar** | Move it, onto the grid; to another track too. With several chosen, they all move as far, one undo step. |
| Drag **lower in it** | Mark a time range, from where you pressed to where you let go, across every track you drag over (as the Range tool does). **Delete** clears what's in it. The pointer is an I-beam there. |
| **⌥ Option**-drag | Copy it (all the chosen ones), from anywhere on it. |
| **⌘ Command** while dragging | Move it freely, off the grid. |
| Drag its left or right edge | Trim it. |
| **⇧ Shift**-drag anywhere on it | Resize it from the nearer edge: grab its right half to move its end, its left half to move its start, without aiming for the edge. A Shift-click alone still chooses. |
| Drag a fade handle | The small handles at the top corners of an audio clip: fade in and fade out. Where two audio clips overlap they crossfade, equal power. |
| Drag a warp marker | Move that moment of the audio ([Warping](#warping)). |

In the empty part of a track:

| Do | To |
| --- | --- |
| Click | Put the cursor there, and choose the track. |
| Drag from the **top half** | A box: every clip it touches is chosen, on every track it crosses. **Shift** or **⌘ Command** adds them to the clips already chosen. The pointer is a crosshair there. |
| Drag from the **bottom half** | A time range, as dragging lower in a clip. |

To join clips: choose them (drag a box over them, or Shift-click each), then
right-click one and choose **Join** (or press ⌘J).

### Editing clips with keys

| Key | Does |
| --- | --- |
| ⌘D | Duplicate the chosen clips, just after themselves. |
| ⌘E | Split at the cursor. |
| ⌘J | Join the chosen clips. |
| ⌫ or Delete | Delete them. With **Edit > Ripple Editing** on, the later clips on the track move back to close the gap. |

### The clip menu (right-click a clip)

For every clip:

| Item | Does |
| --- | --- |
| **Join** (⌘J) | The chosen clips on each track become one clip there, one undo step, on as many tracks as you chose clips on. MIDI clips' notes stay where they played, the gaps silent. Pieces of one recording (split, or trimmed apart) are put back together as they were; other audio clips become a new file, normalised, the clip's gain making up for it, so it sounds as before. A MIDI clip and an audio clip can't become one, nor can a locked clip. (This was Consolidate the Chosen Clips.) |
| **Split at Cursor** | |
| **Duplicate** | |
| **Create Alias Clip** | Duplicates of an alias clip (⌘D or Option-drag) share their notes or audio: edit one, every copy changes. They wear a chain at the top right. **Make Independent** breaks the link; **Duplicate as Alias** makes a linked copy straight away. |
| **Set the Loop to the Clip(s)** | The loop range from the first clip's start to the last one's end. |
| **Delete** | |
| **Loop Its Content** | The clip's notes or audio repeat as you lengthen it. |
| **Reverse** | Plays it backwards. MIDI: the notes and controllers in reverse order, within what the clip plays. Audio: the sound backwards. Again to undo it. |
| **Invert (Upside Down)** | MIDI: the notes flipped, its highest note made its lowest and the rest mirrored between. Audio, **Invert (Polarity, Upside Down)**: the waveform flipped, which sounds the same alone but cancels against a copy. Ticked while on. |
| **Humanise** | MIDI: each note a little different, by chance: its velocity up to 10% softer or harder, its start up to 10% of the editors' grid earlier or later (at 1/16, a fortieth of a beat); lengths kept. One undo step; again for another roll. |
| **Mute**, **Lock** | |

Reverse and Invert work on every chosen clip at once.

For MIDI and audio clips alike, **Detect Chords** writes their chords in the
[Chord lane](#the-chord-lane-the-harmony-lane) (several clips at once).

For MIDI clips, also:

| Item | Does |
| --- | --- |
| **Explode Chords to Tracks** | A track for each voice of the chords, each with the track's plug-ins. |
| **Fix Note Timings and Volume…** | [Section 15](#fix-note-timings-and-volume). |
| **Bounce in Place** | Renders the clip through the track's plug-ins onto a new audio track under it; the clip is muted, not deleted. The new track has the old one's volume, pan, mute and send automation, and what rings on is kept until it's silent (30 seconds at most). 32-bit float. |
| **Transpose** | Up or down a semitone, a fifth or an octave. |

For audio clips, also:

| Item | Does |
| --- | --- |
| **Warp** | How it follows the tempo ([Warping](#warping)); **Texture…**; **The File's Tempo…**; **Add a Warp Marker at the Cursor**. |
| **Transpose** | Pitch-shift. |
| **Normalise** | The clip's gain so its loudest peak is at -0.3 dB. The file isn't changed. |
| **Strip Silence** | One clip for each stretch with sound in it. |
| **Quantise Audio to the Grid** | Every hit moved onto the grid with warp markers. |
| **Context Quantise Audio** | The same, each beat to the grid it was played to: straight, triplet or dotted. |
| **Edit Samples** | Opens the sample editor ([Section 13](#13-audio-editing)). |
| **Split at Transients…** | Asks how sensitive (above), then a clip for each hit: the clip cut just before every drum hit or note it holds, the pieces side by side, so it plays the same. Then move, mute or delete hits one by one. Not on a looped or reversed clip. |
| **Fade In and Out (10 ms)** | |
| **Offline Effects** | Plug-ins rendered into the clip: **Add** one, **Edit Their Settings**, **Render**, or go **Back to the Original**. |

### Warping

Audio follows the song's tempo when it's warped. Right-click the clip and choose the way in **Warp**:

| Way | For | What it does |
| --- | --- | --- |
| **Repitch** | A tape's sound | Faster is higher, slower is lower. |
| **Beats** | Drums and loops | Moves each hit and leaves its sound alone, so it stays punchy. Much slower, there's a gap after each. |
| **Granular** | Drums and textures | Short grains of the sound, closer together or further apart. |
| **Texture** | Pads and sound design | Grains you shape: **Warp > Texture…** sets **Grain Size** (short is grainy, long is smooth) and **Randomness**. |
| **Spectral** | Tonal sounds and whole mixes | Smooth at any tempo. |
| **Voice** | Singers and solo instruments | As Spectral, and **Transpose** keeps the singer's or player's character. |

At its own tempo, a clip that isn't transposed plays exactly as it is, whichever you choose.

![Texture's Grain Size and Randomness](guide/texture-question.png)

Kalibre works from the file's own tempo (**The File's Tempo…**) or from warp markers:
right-click > Warp > **Add a Warp Marker at the Cursor**, then drag a marker
along the clip to move that moment.

### The loop, markers and the cursor

- **The cursor** is where playing starts: click the upper half of the ruler,
  or an empty lane.
- **The loop range**: drag along the lower half of the ruler (or Shift-drag
  anywhere on it). L turns looping on and off.
- **Markers**: double-click the ruler.

### Sections and the song's shape

The **Sections** lane (View > Section Lane) names stretches of the song:
Intro, Verse, Chorus.

| Do | To |
| --- | --- |
| Right-click the lane | **Add a Section from the Loop Range** or **Add a Four-Bar Section Here**. |
| Right-click a section | **Rename…**, **Loop It**, **Duplicate**, **Move Earlier**, **Move Later**, **Delete the Section and Its Bars**, **Delete the Section Only**. |
| **Shift**-drag a section | Move it, and everything in it, to any bar. An outline shows where it lands. What was there moves out of its way. |

The Edit menu changes the song's length:

- **Insert Bars at the Cursor…**: empty bars; everything after moves later.
- **Delete the Loop Range's Bars**: and closes the gap.
- **Duplicate the Loop Range**.

Clips crossing an edge are split; automation, markers, sections and tempo
changes move with them.

### The Chord lane (the harmony lane)

View > Chord Lane. Right-click clips, MIDI, audio or both, > **Detect Chords**
and their chords are written along the lane, spelt for the song's scale. Audio
is listened to in the background, so its chords come a moment later.

**Change a chord, and the music with it.** **Double-click** a chord (or
right-click it > **Change Chord…**), type another (**Cm7**, **F#dim**,
**Bbsus4**, **G7b9**, **C/E**) and click **Change**. The chosen clips under it
follow, or with none chosen every clip playing there:

- MIDI notes move to the new chord's notes, keeping their lengths and velocities.
- In audio, only the notes that differ move: from C to Cm, the E goes down and
  the rest of the sound stays as it was. The changed bar is a file of its own;
  the recording itself isn't touched. Clean chords (piano, guitar, pads) change
  best; a full mix can keep a trace of the old note.

**Name Only** writes the name and leaves the music as it is. Either way it's one
undo step.

Double-click an empty bar to type a chord there. A chord you typed has an
outline, and detection never changes it; type nothing to give the stretch back
to the detected chords. Drag the line between two of
your chords to move the change.

![Double-click the chord lane and type a chord](guide/typing-a-chord.png)

Right-click a chord for **Revoice the Notes Under It** (or the notes in the
loop range), on the chosen clips or every clip with notes there (a
melody's single notes are left as they are):

- **Invert Up** / **Invert Down**: the lowest note up an octave, or the
  highest down.
- **Open the Voicing** (the second note from the top down an octave) and
  **Close the Voicing** (every note packed into the octave above the bass).
- **Fit to the Typed Chord**: each note moves to the nearest note of the
  chord you typed, every note of it played where there are notes enough.
- **Smooth the Voice Leading**: each chord after the first keeps its notes
  but moves each to the octave nearest the chord before.

Each is one undo step.

![A chord's menu on the harmony lane; under it, the violas' chords](guide/harmony-lane-menu.png)

![Smooth the Voice Leading over the loop range: the two chords that jumped brought near the ones before](guide/smooth-voice-leading.png)

### The Tempo lane

View > Tempo Lane. Drag a tempo point up or down; **⌥ Option**-drag to ramp
to it from the point before. **Transport > Ramp the Tempo to Here** adds a
point at the cursor that the one before ramps to. The Time Warp tool moves a
beat to where it falls in the audio ([Section 6](#6-the-toolbox)).

---

## 6. The Toolbox

Hold **⌃ Control** and **right-click** over the arrangement or the piano roll:
the toolbox opens under the pointer. Click a tool to use it; the pointer
becomes that tool. Each area keeps its own tool. Esc closes the toolbox.
Right-click a tool in the box for its modes.

![The toolbox over the arrangement](guide/toolbox-arrangement.png)
![The toolbox over the piano roll](guide/toolbox-piano-roll.png)

| Key | Tool | In | What a click does | Modes |
| --- | --- | --- | --- | --- |
| **1** | **Select** | Both | Choose, move and trim, as always. In the piano roll: the rules in [Section 7](#the-piano-roll). | Normal; Click Adds or Takes Away; Everything at the Click (every clip or note playing at that moment). |
| **2** | **Range** | Both | Drag across tracks to choose a stretch of time; Delete clears what's in it. In the piano roll, drag to choose an area of notes. | |
| **3** | **Split** | Both | Click a clip or note to cut it there. **⌥ Option**-click cuts it into pieces as long as from its start to the click. | Split the Clicked One; Split Every Chosen One. |
| **4** | **Glue** | Both | Click a clip to join it to the next on its track, or a note to the next of its pitch. | |
| **5** | **Erase** | Both | Click or drag over clips, notes and automation points to delete them. | |
| **6** | **Zoom** | Both | Click to zoom in, ⌥ Option-click to zoom out. | Zoom to the Dragged Area; Zoom Horizontally (drag right in, left out); Zoom Vertically (rows taller, Option shorter). |
| **7** | **Mute** | Both | Click or drag over clips or notes to mute or unmute them. Muted notes are drawn hollow. | |
| **8** | **Draw** | Both | Drag in an empty lane for a new MIDI clip; drag over automation to draw it. In the piano roll, click or drag to draw notes, even over others. | |
| **9** | **Line** | Both | Drag a straight line of automation, or a run of notes in the piano roll. | Linear; Curve; S-Curve; Fast Start; Fast End; Steps. |
| | **Play** | Both | Play from where you click. | Play While Held (notes in the piano roll play as the pointer passes); Play from the Click (click again to stop). |
| | **Hand** | Both | Drag to move around without zooming. | |
| | **Drumstick** | Piano roll | Click or drag to paint hits a grid step long; click a hit to take it away. | |
| | **Time Warp** | Arrangement | Click to put a tempo change on the nearest grid line. Drag a beat to where it falls in the audio: the tempo before it changes to fit. | |
| | **Run** | Piano roll | Drag a straight line from a run's first note to its last: a run or glissando through the scale. Drag its ends or its line to change it; click its line for its settings. See [Runs](#runs). | Song's Scale; Fitted to the Chords; Arpeggio; Chromatic; Whole Tone; Pentatonic; Glissando. |

The number keys choose tools in both areas at once (an area that hasn't the
tool keeps its own). Play, Hand, Drumstick, Time Warp and Run have no key until
you give them one in **Help > Keys**. Right-click still removes notes in the
piano roll, whatever the tool.

![A range across two tracks, and muted notes drawn hollow](guide/range-muted.png)

---

## 7. Writing Notes: the Editors

Press **E** (or click **Editor** in the lower zone) with a MIDI clip chosen.
Five editors, chosen along the top of the zone, all write into the **same
clip**: the piano roll shows every note; the others show their own.

### The editor bar

| Control | Does |
| --- | --- |
| **Piano Roll, Drums, Steps, Euclidean, Notation** | The editor. |
| **1/16** | The editor's grid: what notes snap to, and how long a new note is (with triplets). |
| **Snap** | Snap to the grid. Hold ⌘ while dragging to move freely. |
| **Quantise** (Q) | Move the chosen notes (or all of them) onto the grid. Right-click it for **Context Quantise** (⇧Q, below). |
| **Legato** | Lengthen the chosen notes up to the next one. |
| **Step Input** | Write notes from a MIDI keyboard (below). |
| **Select ▾** | Choose notes by what they are (below). |

**Context Quantise** (⇧Q; **Edit > Context Quantise**; right-click
**Quantise**) quantises to the grid value you've chosen (1/16, say) but keeps
each beat's feel. Beat by beat, it works out what the notes there were played
to: **straight** (the value), **triplets** (three in the space of two) or
**dotted** (a dotted rhythm's notes between the value's lines). Each beat
goes to its own. Four on the floor stays on the beat, a triplet fill stays
triplets, sixteenths stay sixteenths. Straight is kept unless triplets or
dots clearly fit better, so loose straight playing isn't made into
triplets. The message line says how many beats were which. One undo step.
For audio, right-click a clip > **Context Quantise Audio** places its hits
the same way, with warp markers.

![Before: four on the floor, a triplet fill, sixteenths and sixteenth triplets, played loosely](guide/context-quantise-before.png)

![After Context Quantise at 1/16: each kept as it was played, now in time](guide/context-quantise-after.png)

When the window is too narrow for everything on one row (a 1440-point
screen with the browser open), the grid, Snap, Quantise and the tools after
them go on a second row under the editors' names.
| **CC Lanes…** | Which controller lanes are shown under the notes. |
| **Auto** | Draw the CC lanes as AutoCC would play these notes ([Section 15](#16-orchestral-tools)). |

Under the notes, **Velocity ▾** (at the left of the lane) chooses what the
lane shows and sets; in Drums and Steps it's a button on the bar.

### The piano roll

![The piano roll, with the scale shaded](guide/piano-roll.png)

When notes are moved or added out of view (a key, a command, Undo, an AI
agent), the piano roll scrolls just enough to show them.

**The mouse rules** (with the Select tool):

| Do | To |
| --- | --- |
| Click empty space | Add a note. Drag to make it longer. A new note is as long as the last one added, clicked or stretched. |
| **Right-click** a note | Remove it. |
| **Right-drag** over an area | Remove everything in it. |
| Drag a note's body | Move it, with every chosen note. |
| Drag a note's edge | Stretch or shorten it. |
| **Shift**-drag | Choose an area. |
| **Shift**-click | Choose every note from the last one clicked to this one. |
| **⌥ Option**-click | Add a note to the choice. |
| **⇧⌥ Shift-Option**-click | Take a note out. **Shift-Option**-drag takes an area out. |
| **⌥ Option**-drag | Copy the notes. |
| **⌘ Command** while dragging | Off the grid. |
| Click a key on the keyboard | Hear the note. |

**Keys in the piano roll:**

| Key | Does |
| --- | --- |
| ↑ / ↓ | The chosen notes up or down a semitone. |
| ⇧↑ / ⇧↓ | Up or down an octave. |
| ← / → | Earlier or later by a grid step. |
| ⇧← / ⇧→ | Earlier or later by a bar. |
| ⌫ or Delete | Delete the chosen notes. |
| ⌘A | Choose every note. |
| Esc | Let go of the notes (again: leave the piano roll). |

**Edit menu, for notes:** Quantise, Legato, Humanise, **Join the Chosen
Notes**, **Split the Chosen Notes at the Cursor**, **Transpose** (up or down
1, 7 or 12).

**Velocity ▾** chooses what the lane under the notes shows and sets:

| Option | Is |
| --- | --- |
| **Velocity** | How hard the note is played. |
| **Note Chance** | How often the note plays, out of 100: at 50% about every other time. |
| **Random Velocity Range** | How much softer or harder it may play, chosen afresh each time. |
| **Random Timing** | How many milliseconds early or late it may play, chosen afresh each time. |
| **Note Delay** | How many milliseconds later (or earlier, below the middle) the note plays, on top of its track's and articulation's delays. |
| **Articulation Map** | The track's map ([Section 15](#16-orchestral-tools)). |

Set to a controller, pitch bend, pressure or a note's MPE bend, pressure or
slide, the same menu has **Clear Lane** at the top: everything drawn in that
lane goes, as one undo step. Right-drag along it to clear only part.

Chance, random velocity and random timing are chosen afresh every time a note
plays, in exports too.

![Each note's own delay in the lane under the notes](guide/note-delay-lane.png)

### Predictive MIDI

**Track > Predictive MIDI** (off until you turn it on) suggests the rest of what
you're writing. Put a note or two in a clip, and how they might go on
appears after them, **darker**, to the clip's end or four bars on.

| Key | Does |
| --- | --- |
| **Tab** | Keeps it: the notes go into the clip, chosen, in one undo step. |
| **⌥ Option-Tab** | Has another idea. On Windows, **Shift+Tab** (Windows keeps Alt+Tab for itself). |
| **Esc** | Lets it go, until you put in another note. |

It goes on in your rhythm, near the notes you wrote, in the song's key (or the
key your notes are in, if that's another). Chords go on as chords, and drums
as a beat. The more you put in, the closer it follows. It isn't heard, saved or exported until you
keep it, and the mouse works as if it weren't there.

![Three notes, and how they might go on](guide/predictive-midi.png)

### Note colours, chord tones, ranges and doubling

- **View > Note Colours**: notes coloured **By Track** (as before), **By
  Velocity** (blue when soft, through green and amber, to red when hard) or
  **By Pitch** (every C one colour, every C♯ another).
- **View > Chord Tones on Notes**: each note shows what it is in the chord
  sounding when it starts: **R** (the root), **3**, **b3**, **5**, **b7**,
  **7**, and the extensions **9**, **11**, **13** in quieter text. A chord
  you typed on the chord lane says it outright.
- **Playable ranges**: the keys an instrument can't play are dimmed, read
  from the track's name (Flute, Violas, Bass Clarinet, Tbn and about 80
  more). **Track > Playable Range…** sets it by hand (C1, F#5; middle C is
  C3); leave it empty for the name's.
- **Who doubles a note**: point at a note and every other track playing the
  same note then is outlined in the arrangement, **Doubles it** (or **Doubles
  it in octaves**), and the message line names them.

![Chord tones on the violas' chords, notes coloured by velocity, a run, the chords typed on the chord lane, and CC1 as dynamics](guide/chord-tones-and-velocity.png)

![The same notes coloured by pitch](guide/notes-by-pitch.png)

![A note pointed at: the Keys play it too, outlined](guide/doubling-lit.png)

### Playing chords in

**Play Chords** (the top bar, or **Edit > Play Chords to Revoice**) turns your
MIDI keyboard into a way of rewriting harmony: choose clips (or draw a range
with the Range tool, over several tracks), click **Play Chords**, and play.

- Each chord you play counts when you let go of every key. It replaces the
  chord at the cursor, and the cursor moves to the next chord. Click in the
  ruler to go back to one. While the song plays, it replaces the chord where
  the playhead was as you began the chord: play along to rewrite as it goes.
- **MIDI clips keep their rhythm and movement**: every note keeps when it
  starts, how long it is and how loud; only its pitch changes, to the part
  it played in the chord before (root to root, third to third, fifth to
  fifth, seventh to seventh). Triplet staccatos in C major, played as E
  minor, are the same triplet staccatos spelling E minor; an arpeggio still
  rises and falls as it did; a passing note moves as the root moved. Play
  an inversion (E at the bottom of C major) and the lowest note becomes E.
- **Audio clips**: the piece under that chord is cut out and moved up or down
  by as far as the root moved (from the chord that was there: the MIDI's,
  else the harmony lane's, else the song's key), the nearer way, keeping its
  tempo (Spectral warping). Audio can follow the root: it can't turn major
  into minor. A single note is enough for audio.
- The chord you played is written on the harmony lane, so you see the new
  progression. Each chord is one undo step.
- How far a chord reaches: until the clips' harmony changes, and never more
  than a bar (so a bar of repeated C major is one chord to play). Audio
  only: the chords typed on the harmony lane, else the ones heard, else
  each bar.

![Play Chords on: the top bar's button lit, the message line saying where the next chord goes](guide/play-chords.png)

### Small note tools

- **Edit > Double an Octave Up** / **Down**: a copy of each chosen note (or
  every note in the clip) an octave away.
- **Edit > Remove Duplicate Notes**: notes of one pitch played twice
  together become one, the longest, at the loudest.
- **Track > Carry On in the Same Combination**: choose a note, and its track
  and every track doubling it are chosen and armed for MIDI. What you play
  next, they all play: record to carry on the phrase with the same
  instruments.

**Give the chosen notes to other tracks**: write a sketch (a piano part, say),
choose the notes for one instrument, and give them to it. **Select ▾** in the
piano roll chooses a voice for you: **Select the Top Notes** (the tune on
top), **Select the Bottom Notes**, **Select Roots**, **3rds**, **5ths**...;
or choose notes by hand. Then **Select ▾ > Give the Chosen Notes To…** (or
**Edit > Give the Chosen Notes To…**), tick the tracks (Violin 1, Flute, as
many as you like) and click **Give**. Each gets a copy at the same place in
the song: into its clip there, or a new clip from that bar. Tick **Take Them
Out of This Clip** to move them instead. Articulations and runs belong to the
sketch's track, so the copies are ordinary notes. One undo step.

![Select the Top Notes, then Give the Chosen Notes To… in the Select menu](guide/give-the-chosen-notes-menu.png)

![Give the Chosen Notes To: Violin 1 and Flute ticked](guide/give-the-chosen-notes-to.png)

![The top line given to Violin 1 and Flute, each in a clip of its own](guide/notes-given-to-tracks.png)

![Double an Octave Down on the horn's chords](guide/double-an-octave.png)

![Carry On in the Same Combination: the tracks doubling the note, chosen and armed for MIDI](guide/carry-on.png)

### Runs

A run is a fast line from one note to another, kept as one thing so you can
change it later. Each run shows as a line over its notes.

**Draw one with the Run tool**: hold **⌃ Control**, right-click in the piano
roll and choose **Run** (right-click it there for its scale). Then:

- **Drag** from where the run starts (its first note) to where it ends (its
  last note, and when). It follows the scale as you drag, and you hear the
  note under the pointer.
- **Drag either end** (the round handles) to change that note and when it
  falls: the end's handle changes how long the run is.
- **Drag the line** to move the whole run, later or earlier, higher or lower.
- **Click the line** to choose its notes and change its scale, how loud it
  starts and ends, or **Make Ordinary Notes**.
- **With the ordinary Select tool too**: once a run is chosen (click one of
  its notes), its round handles show, and dragging one changes that end
  just as the Run tool does.
- **⌘ Command** while dragging: off the grid.

Each drag is one undo step.

![The Run tool: the run's line, its ends to drag](guide/run-tool.png)

Or from **Edit > Runs**:

![Edit > Runs > Add a Run…: its ends, length, scale and velocities](guide/add-a-run.png)

- **Add a Run…**: from the chosen note (or the cursor), to a note, over so
  many beats, through a scale, from one velocity to another.
- **Turn the Chosen Notes into a Run**: three or more notes read as one line,
  in the scale they fit.
- **Edit the Run…**: choose its notes, then change any of it; its notes are
  made again. **Make the Run Ordinary Notes** lets them go.

Runs go through **The Song's Scale**, **The Song's Scale, Following the
Chords** (each note fitted to the chord sounding where it falls), **The
Chords' Notes (Arpeggio)**, **Chromatic**, **Whole Tone**, **Pentatonic**,
or a **Glissando** (every key, each note running into the next).

### Select ▾

| Item | Chooses |
| --- | --- |
| **Select Roots, 3rds, 5ths, 7ths, 9ths, 11ths, 13ths** | That note of each chord. |
| **Select Every Beat / Every Off Beat** | Notes on (or off) the beat. |
| **Select the Bottom Notes / the Top Notes** | The bass line or the top line. |
| **Select All**, **Select None** | |
| **Explode Chords to Tracks** | A track a voice. |

### Step input

Click **Step Input**, then on a MIDI keyboard **hold the notes** of a chord,
**press a number** for its length, and **let go**: the notes are written at
the cursor, and the cursor moves on.

| Key | Length |
| --- | --- |
| 1 | 1/128 |
| 2 | 1/64 |
| 3 | 1/32 |
| 4 | 1/16 |
| 5 | 1/8 |
| 6 | 1/4 |
| 7 | 1/2 |
| 8 | 1/1 (a whole note) |
| 9 | Dotted (half as long again) |
| 0 | Triplet (two-thirds as long) |
| - | A rest that long |

It works in the piano roll, notation and the drum grid.

### CC lanes

Under the piano roll and notation: any of the 128 controllers by their
standard names (Modulation, Breath, Volume, Expression, Sustain), pitch bend,
pressure, and each note's MPE bend, pressure and slide. **CC Lanes…** chooses
them. Draw in a lane with the mouse; right-drag along it to clear what's
there. Click a lane's name (**CC 1 ▾**) for **Clear Lane**, **Remove
Lane** and **Show Lanes**.

On the CC 1 lane's menu, **Show as Dynamics** writes the line as a score
would: **pp** to **ff** at its peaks and valleys, and hairpins where it rises
or falls between them. Most orchestral libraries play their dynamics from
CC1, so this is how loud each phrase is. A small wobble isn't written.

![A swell drawn in the CC 1 lane, shown as pp, ff, pp and hairpins](guide/cc1-as-dynamics.png)

![CC lanes drawn by Auto, under a violin line](guide/auto-cc.png)

### Drums

![The drum grid](guide/drums.png)

A grid of drum hits, a row a drum.

| Do | To |
| --- | --- |
| Click an empty cell | A hit (velocity 100). **Shift**-click: velocity 127. |
| Drag a hit up or down | Its velocity (or what **Velocity ▾** chooses). |
| Click a hit | Take it away. |
| Right-click | Take it away. |
| **Swing**, **Gate** | Every second step played late; how long each hit sounds. |
| **Random** | A new groove from Good Idea, every click (Undo puts the old one back). |

**Velocity ▾** here also has **Repeat**: 2 is two quick notes in the step, 4
a roll.

### Steps

![The step sequencer](guide/steps.png)

One note a step. Height is pitch; the bar inside is velocity.

| Do | To |
| --- | --- |
| Click a step | Turn it on (starting on the step before's pitch, so lines draw quickly). Click again to turn it off. |
| Drag up or down | Its pitch (in the scale, when it's shaded). |
| **⌥ Option**-drag | Its velocity (or what **Velocity ▾** chooses). |
| Double-click | Tie it to the next step (one undo step). |
| Right-click | Turn it off. |
| **Swing**, **Gate** | Every second step played late; how long each note sounds. |
| **Random** | A new tune from Good Idea in the song's key, moved by whole octaves to where the track's other notes are: on a bass, down with the bass. |

### Euclidean

![The Euclidean sequencer](guide/euclidean.png)

Rhythms spread as evenly as possible over a number of steps: each row is a
drum, with **Steps**, **Hits** and **Rotate** dials. Turn a dial and let go:
the rhythm is written into the clip. **Add Drum** adds a row; click a row's
name to choose its drum. **Random** rolls new rhythms for every drum.

### Notation

![Notation](guide/notation.png)

The notes on a staff, spelt for the song's key. Up to four bars fill the
staff's width. Notes played in, or humanised, a little off the grid are shown
where they were meant: each start and end on the nearest 1/32 or 1/16
triplet, so no tiny rests or tied scraps. The notes themselves aren't moved.

| Do | To |
| --- | --- |
| The note buttons | The value of the next note: whole to thirty-second. |
| **.** | Dotted. |
| **3** | Triplet. |
| **Rest** | Move the cursor on by the value, leaving a rest. |
| Click on the staff | A note at the cursor, at that line or space. **⌥ Option**-click: sharpened; **Shift**-click: flattened. |
| Click a note | Choose it. |

---

## 8. Plug-ins and Devices

Press **D** for the Devices tab: the chosen track's plug-ins, side by side,
in the order the sound passes through them. MIDI effects always come before
the instrument, then the audio effects.

![The device rack](guide/window.png)

### Adding plug-ins

Click **+ Add** (or Track > Add a Plug-in…): **MIDI Effects**,
**Instruments**, **Audio Effects** and **Kalibre** (Kalibre's own devices,
[Section 9](#9-kalibres-own-devices)). Or drag one from the browser's
Plug-ins tab onto a track, or straight into the **Devices** tab of the lower
zone: the rack is outlined while you drag, and the plug-in goes between the
ones either side of where you let go (MIDI effects still come first, then
instruments, then audio effects). With no track chosen, a new track is made
for it. The rack moves along to show the one you added.

Every list of plug-ins to choose from is in the same three parts, **MIDI
Effects**, **Instruments** and **Audio Effects**, each under its heading and
by maker: + Add and its **Kalibre** menu, the browser's Plug-ins tab, a
clip's offline effects, the Container's, Multiband's and Stereo Split's
plug-ins, X/Y Morph's corners, and a drum pad's **Play It with a Plug-in**.
A place that only takes one kind (a drum pad: instruments) lists only that
one. Every one of these slots also lists Kalibre's own devices of its kind,
under **Kalibre: Instruments** or **Kalibre: Audio Effects** (the Synth, the
Sampler, Reverberator and the rest), so they work before you've scanned
anything; the devices that hold plug-ins themselves (the Container,
Multiband, Stereo Split, X/Y Morph, Drum Pads, Kalibre Drums) and Hardware
Insert aren't offered there. An instrument that also sends MIDI (Riffer, Scaler) is under MIDI
Effects too.

**Random**, under **+ Add**, replaces the chosen track's devices with ones
chosen by chance (**Shift-click** adds them to the devices it has instead), as
the top bar's Random chooses them: an instrument if the track plays notes and
has none (one that plays drums for a track named Drums, Beat or Perc, when
you have one), one or two effects, and now and then a MIDI effect. They come
from your scanned plug-ins and Kalibre's own. A return, a folder or a track
of audio clips gets effects only. The master gets nothing by chance: Random
isn't shown when the master is chosen. It's one undo step; click it
again for more. A scanned plug-in that can't be loaded any more (moved or
deleted since its scan) is left out, and the message line says so.

### Each plug-in's buttons

| Button | Does |
| --- | --- |
| **⏻** | Switch it off: unloaded from memory, its settings kept. Switch it on to load it again. Its delay is kept in its place, so the tracks stay lined up. |
| **B** | Bypass: the sound passes untouched, the plug-in still loaded. |
| **Random** | Randomises its controls, for a new sound. [Below](#a-plug-ins-random). |
| **Set A / Set B** | Two settings to compare: click to switch. Copy one to the other in Presets. |
| **Presets** | **Save Preset…**, your saved presets, and **The Plug-in's Own** programs (Kalibre's own: **Factory Presets**, eleven for Kalibre Synth). |
| **Match** | Match Loudness: keeps what comes out as loud as what goes in (short-term loudness, LUFS-S). The amount is shown beside it. |
| **👁** (the eye) | **Window Off**: its window isn't made, which lets go of the memory it takes (often the most a plug-in uses) and the processor time it spends drawing itself. It still plays, with all its settings; the eye is struck through and lit. Click it again to see the window. Kept with the song, for each plug-in. Off by default: every plug-in shows its window until you turn it off. Plug-ins only, not Kalibre's own devices. |
| **📷** (the camera) | A picture of its window for the browser's Plug-ins tab: shown at its own size for a moment, photographed, put back ([Plug-in pictures](#plug-in-pictures)). Plug-ins only, not Kalibre's own devices. |
| **⧉** | Move its window out of the rack into a window of its own, and back. Its place in the rack keeps its width meanwhile, so ⧉ stays where it was. Closing that window (its close button, or ⌘W while it's in front) puts it back. |
| **…** | **Move Left**, **Move Right**, **Sidechain From** (another track), **Its Other Outputs as Tracks**, **Automate the Last Touched Control**, **Modulate the Last Touched Control**, **Remove**. |

Each plug-in's window is drawn inside the rack, fitted to the lower zone:
resizable ones take the size, others are shown smaller, never stretched or
bigger than they are. **Swipe sideways with two fingers** to move along the
rack. Every action on a plug-in is one undo step.

**Questions and plug-ins.** When Kalibre asks something ("Save project?"),
the question appears near the top of the window, just
under the top bar, and every plug-in's window steps aside until you answer,
those in the rack and those in windows of their own. The Mac's **Open** and
**Save** panels appear near the top of the screen, in front of plug-ins'
windows.

![A question near the top, under the top bar](guide/question-at-the-top.png)

![A plug-in shown smaller to fit a short zone](guide/fitted.png)

![A plug-in's buttons: the camera beside the window button](guide/camera-button.png)

![Window Off: the eye, then struck through, the window gone](guide/window-off.png)

### A plug-in's Random

**Random**, beside **B** on each plug-in, sets its controls by chance: a new
sound from the same plug-in. Click again for another; it's one undo step, so
**Undo** goes back to how it was. It never writes automation, even while the
song plays.

It leaves alone every control for **volume** (Volume, Gain, Level, Output,
Input, Trim, Makeup, a limiter's Ceiling and Threshold, an envelope sent to the
amp), **tuning and pitch** (Tune, Pitch, Fine, Coarse, Transpose, Detune,
Octave, Semitones, Note, Cents, Root, Pitch Bend, Vibrato, Drift, a sample's
Speed, an oscillator's frequency), switches that could **silence** a sound
source (Osc 1 On), and settings that **aren't the sound**: presets, bypass,
mute and solo, monitoring (Delta, Listen), quality and oversampling, MIDI,
polyphony and the wheels. Controls with no real name (#001, Param 12) and
macros are left too: they could be wired to volume or pitch. The names come
from what the plug-ins themselves call their controls.

Pitch tools (Auto-Tune, Little AlterBoy, pitch shifters, tuners) and utilities
(gain, trim, meters, analysers) have no Random: their controls are all volume
or pitch. The button is dimmed, and says why.

To see exactly what it does to your plug-ins, use the **Random Settings
Report** in the Plug-in Manager.

![Random, beside B on a plug-in](guide/device-random.png)

### Sidechains

**…** > **Sidechain From** chooses the track a compressor (or any plug-in with
a sidechain input) listens to. It's heard in freezes and bounces too.

### Instruments with several outputs

**…** > **Its Other Outputs as Tracks**: each further output of a
multi-output instrument (a drum sampler) plays on its own track.

### Plug-in delay compensation

Every track is lined up for the plug-ins' delays, to the sample; the top
bar's **Delay** says how much in all. Automation is lined up too: a lane on
the fader, a send, or a plug-in after one that delays the sound is read as
late as the sound reaches it, so a mute, a volume step or a filter sweep
lands exactly under the sound it was drawn under, round a loop as well.

### Using every core

Tracks' plug-ins play side by side on all the Mac's performance cores. It's
on by default: **Use Every Core** in the browser's Audio tab switches it. The
sound is exactly the same either way. When there's nothing to share out (one
track's plug-ins play one after another), the other cores rest rather than
wait busily, so a fanless Mac stays cool and its plug-ins at full speed.

While a song plays with a buffer of 256 samples or less, Kalibre also plays
the tracks you aren't touching a moment early, so a small buffer has much less
to do in time. The track you've chosen, any that's armed or monitored, and any
with a plug-in's window open are played at once, and so are every fader, pan
and send. The sound is the same; only a change to a track you haven't chosen
(a note moved, a curve drawn) is heard up to a twentieth of a second later.

### Using less of the processor and memory

- **Turn off the windows you aren't using** (the eye on each plug-in): a
  plug-in's window often takes more memory than its sound, and many keep
  drawing their meters even when you're not looking.
- A plug-in scrolled out of view in the rack isn't drawn: its window is
  hidden until you scroll back to it, and none are drawn while the lower zone
  shows another tab or is shut. Its window still takes memory: the eye lets
  go of that.
- **The buffer size** (the browser's Audio tab): smaller is quicker to hear
  but costs more of the processor; 128 or 256 while mixing, 64 or less when
  playing an instrument live.
- **Switch off** (⏻) plug-ins you've stopped using for now: they're unloaded
  from memory with their settings kept.
- **Freeze** a finished track: it plays from a file and its plug-ins are
  unloaded.
- Kalibre itself keeps every undo step's plug-in settings once, not once a
  step, and treats very quiet sound (a reverb's tail dying away) as silence
  where it would otherwise slow plug-ins down.

---

### Loading and freezing as needed

- **Track > Load Instruments Only When Needed**: a track with an instrument
  but no clips, that isn't chosen or armed, waits with its plug-ins unloaded
  (their settings kept); its header says **Unloaded until chosen**. Choose
  it, arm it or give it a clip, and it loads.
  A big template uses only the memory of the tracks being played.
- **Track > Freeze Tracks When the Computer Is Busy**: when a playback comes
  near the computer's limit, the heaviest tracks you aren't working on are
  frozen once it stops (it plays their audio instead of their plug-ins).
  Choose a frozen track to unfreeze it.
- **Track > Activate Plug-ins** and **Deactivate Plug-ins**: every plug-in on
  the chosen tracks switched on or off at once. Off, they're unloaded and
  their settings kept, until you switch them on: a track with clips stays
  quiet and takes nothing, which loading as needed doesn't do for it.
  **File > Import… > DAWproject Tracks…** can bring tracks in this way.
- **Keep Loaded**: while either is on, a track either could act on has an
  **L** on its header. Click it (it lights) and that track is never
  unloaded or frozen for you: an instrument you want ready to play the
  moment you reach for it. Click again to let it be. It's kept with the
  song, and Undo takes it back.

![A track waiting unloaded: "Unloaded until chosen" under its name](guide/unloaded-until-chosen.png)

![Loading as needed on: the Keys kept loaded](guide/keep-loaded.png)

## 9. Kalibre's Own Devices

All under **+ Add > Kalibre**. Every control of every one, and how to get
what it makes into your song, is in **[the devices manual](DEVICES.md)**.

| Device | Kind | What it is |
| --- | --- | --- |
| **Kalibre Synth** | Instrument | A simple synthesiser. |
| **Kalibre Drums** | Instrument | A drum kit: pads of samples or plug-ins, with its own steps that play with the song or drag out to the timeline. [Below](#kalibre-drums). |
| **Drum Pads** | Instrument | 128 pads, one for each note, sixteen shown: each a sample or a plug-in, with its own volume, pan, mute, solo and choke group. [Below](#drum-pads). |
| **Clip Launcher** | A track's instrument | A grid of clips (samples, or clips from the arrangement rendered to audio) that loop in time with the song while it plays; buttons on each clip, column and row choose which. Not under + Add: **Track > Add Clip Launcher Track**. [Below](#clip-launcher). |
| **Kalibre Sampler** | Instrument | Plays a sample three ways (**Mode**): **Keys**, across the keyboard; **Slices**, cut at its hits, a key each from the root note up; **Granular**, as many short grains, so **Speed** changes how fast it plays without changing its pitch (0 holds it still). [Below](#kalibre-sampler). |
| **Trombolese** | Instrument | A physical model of a trombone crossed with an oboe: one note at a time, sliding between held notes; Bore and Reed morph, the mod wheel on the bore. In tune from note 34 to 84. |
| **Hardware Insert** | Effect | Outboard gear in the chain: out to the interface and back, its round trip measured. |
| **Notepad** | Effect | A page to type notes into, saved with the project. The sound passes untouched. [In detail](DEVICES.md#notepad) |
| **X/Y Morph** | Instrument or effect | Four corners, each a plug-in or a sample, mixed by where the dot is on a pad. A corner's plug-in opens in a window of its own when it's loaded; click its letter (**A** to **D**) to open it again, right-click to change it. Sample corners play the track's notes. X and Y can be automated and modulated. |
| **Container** | Effect | Up to eight plug-ins in a row, each on a band, the mid or the sides. |
| **Multiband** | Effect | The spectrum in 2, 3 or 4 bands, the crossovers dragged on a picture of the sound (never past one another), up to four plug-ins on each band, each band with On, Solo and Volume. [Below](#the-multiband). |
| **Stereo Split** | Effect | The sound split by where it sits: **Left, Middle, Right** (each frequency by its place, the two edges dragged on a vectorscope) or **Middle and Sides**; up to four plug-ins on each part, each with On, Solo and Volume. [Below](#stereo-split). |
| **Note Splitter** | MIDI effect | A chord's notes, top to bottom, each to another track. |
| **Instant Virtual Instrument** | Instrument | Builds an instrument from a sample, in its own window. |
| **ScaleView** | MIDI effect | Shows the scale and names the chord played through it; the sound is unchanged. Put it before the instrument. |
| **Modulators**: LFO, ADSR Envelope, ADR Envelope, Envelope Follower, Wavetable | Modulator | Move any control of the track's plug-ins up and down by themselves; shown at the left of the rack. [Section 12](#modulators). |
| **Midi Evolver**, **Transient Shuffler**, **Reese Basser**, **Reverberator**, **Instrument Creator** | Various | The family's JSFX, exactly as REAPER runs them, each with its own window. Their sliders are parameters you can automate. |
| **AutoCC** | MIDI effect | Plays CC curves while you hold keys, so you needn't ride the mod wheel: CC1, CC11, CC7, CC21 and up to three of your own rise, hold and fall with each note. Put it before the instrument; choose Strings, Brass or Woodwinds in its window. [In detail](DEVICES.md#autocc). |
| **Legato Creator MIDI** and **Legato Creator** | MIDI effect, then audio effect | Legato for a library without it, from the library's own sound: put Legato Creator MIDI before the instrument and Legato Creator after it, on the same track; they find each other. Its settings (Transition time, Style, Attack hide…) are above its window. Adds 250 ms of delay, made up for on playback. [In detail](DEVICES.md#legato-creator). |
| **Audio Drawer** | Instrument | Draw a sound with Photoshop's tools (brush, eraser, smudge, clone…), start from its library of shapes and sounds or drop in a file, and play it from the keys as an oscillator or a sample. [In detail](DEVICES.md#audio-drawer). |
| **Filter Drawer** | Audio effect | Draw a filter: how loud each frequency comes through, over the sound's spectrum, with the same tools. [In detail](DEVICES.md#filter-drawer). |
| **EQ Drawer** | Audio effect | Draw an EQ curve and it finds the bands (bells, shelves, cuts) that make it; move them by hand or automate them. [In detail](DEVICES.md#eq-drawer). |
| **Audio Gen** | Instrument | A drum machine whose sixteen sounds are equations: press Generate for a new loop, change any number of any sound, or drop a drum loop on it and it finds the equations closest to it. Notes 36 to 51 play its pads. [In detail](DEVICES.md#audio-gen). |
| **Waveshape Drawer** | Audio effect | Draw a distortion: what each level coming in comes out as, from gentle tape to fuzz and wavefolding. [In detail](DEVICES.md#waveshape-drawer). |
| **Audio Visualizer** | Audio effect | Twenty-five pictures that move with the music on the track; the sound is unchanged. [In detail](DEVICES.md#audio-visualizer). |

A JSFX's own settings (REAPER's sliders) are shown above its window. The
Drawers' windows have their own controls for them, so there they start
folded away: **Show Sliders** opens them, **Hide Sliders** folds them; the
song remembers which. More than eight scroll.

Click in a Drawer or Audio Gen to use its own keys: **Tab** moves between its
controls, the arrows move the one you're on, and its ⌘ keys (⌘Z, ⌘= and the
rest in its menus) act on it and not on the song. ⌘ keys it doesn't use, such
as ⌘S, are still Kalibre's. Click outside it to undo in the song.
| **Midular**, **MIDI Production Center** | MIDI effects | MIDI samplers: right-click > **Load the Chosen MIDI Clip** (MIDI Production Center's own **Load Item** button works too). The phrase is saved with the song. |
| **Starting Blocks**, **Starting Blocks Notation**, **Midi Catalogue** | MIDI effects | Ideas to start from, in their own windows. **Audition** and **Play with the Song** play through the instrument after them; **Insert at Cursor** puts the block on the track at the playhead (Midi Catalogue's sections a track per instrument). In Starting Blocks and its Notation, an arpeggio or a run on **Random** keeps its order until you click **Shuffle**. |
| **Good Idea** | MIDI effect | Ideas for starting a track. **Insert** puts the idea in the song at the playhead; drums on channel 10. |
| **Orchestration Helper** | Tool | Its database beside the track: search, pages, Text Size. |

![Kalibre Synth and Kalibre Sampler](guide/synth-sampler.png)
![Reese Basser and Reverberator, the family's JSFX](guide/jsfx.png)

### Kalibre Sampler

Drop a sample on it (from the Sounds tab or the Finder) or click **Load
Sample…**. Or click **Random Sample** for any sound from your Sounds folders:
a loop, a one-shot, a note, a texture. Click again for another; ⌘Z goes back
to the one before. When the sound is one note (a pad, a bass note, a voice),
its **Root Note** is set to that note, however it was loaded, so it plays in
tune from the keys; Random Sample's message says which. Each new sample, however it's loaded, is one undo
step.

**Keys**, **Slices** and **Granular**, along its top, choose how it plays; each
shows only its own knobs (Loop in Keys and Granular, Slice Sensitivity in
Slices, the grains in Granular). **Click the waveform** to hear the sample from
there, as it is; click again and the last one stops as the new one starts.
A yellow line follows it. Its knobs, group by group:

| Group | Knobs |
| --- | --- |
| **Pitch** | **Root Note** (the key that plays the sample as it is; in Slices, the key of the first slice), **Tune**. |
| **Sample** | **Start**, **End** (the part played), **Loop** and **Loop Start** (Keys and Granular). |
| **Filter** | **Cutoff**, **Resonance**, **Velocity** (how much playing harder makes it louder). |
| **Envelope** | **Attack**, **Decay**, **Sustain**, **Release**, **Volume**. |
| **Play** | The mode is the buttons along the top (an automatable parameter, Mode, too). **Speed**: how fast the sample is played, 0 to 4 times. In Keys and Slices it's like tape, faster is higher (Tune can bring it back down); in Granular the pitch stays where the key puts it. **Slice Sensitivity**: higher finds quieter hits, so more slices. |
| **Grains** | Granular only. **Grain Size** (10 ms to half a second), **Density** (grains a second), **Spray** (how far each grain wanders from the reading point), **Position** (where in the sample it starts reading). |

In **Slices**, the waveform shows a line where each slice starts, named with
its key. A slice plays to the next hit and stops, with a 3 ms fade so it
never clicks; keys past the last slice play nothing. Split a drum loop
into a kit: Slices, then play the hits from the keys.

![Kalibre Sampler in Slices: a drum loop cut at its hits, a key each](guide/sampler-slices.png)

### Kalibre Drums

A drum kit with its own steps. **Add > Kalibre > Kalibre Drums**.

![Kalibre Drums: samples on most pads, a synth on the clap, a beat in its steps](guide/kalibre-drums.png)

**Pads.** Eight to start (Kick, Snare, Clap, Closed Hat, Open Hat, Low Tom,
High Tom, Crash), up to 16 with **+ Pad**. Each plays a **sample** or a
**plug-in**:

- **Drag a sound** from the Sounds tab (or the Finder) onto a pad's row.
- **Drag a plug-in** from the browser onto a pad's row, or right-click the
  pad > **Play It with a Plug-in**: a drum synth plays that pad. Click the
  pad's name to see its plug-in beside the steps.
- **Random Samples** gives every pad a drum sound from your Sounds folders, a
  kick for the kick, a snare for the snare, told as the Sounds tab's **Drums**
  tells them ([how](#how-a-drum-is-told)): by name, folder, length and the
  shape of the hit. Never a loop or another instrument; never the same one
  twice. Pads with plug-ins keep them. Click again for others; **Undo** for
  the last.

Click a pad's name to hear it. **M** mutes it; the two knobs are its volume
and pan. Right-click a pad for **Rename…**, **Played by** (its note),
**Choose a Sample…**, **Note Sent to the Plug-in**, **Clear Its Sound**,
**Choke Group** (pads in a group stop each other: the closed hat stops the
open one, as on a real kit) and **Take Out This Pad**.

**Steps.** Click a step on or off; drag along a row to paint; **Option**-click
for a loud, then a soft hit. **16 Steps ▾** chooses 8 to 64 steps, each an
eighth, a sixteenth, a sixteenth triplet or a thirty-second. **Swing** plays
every second step later. **Random Beat** is a new groove from Good Idea on
your pads, every click. **Clear** takes every hit out.

**Play Pattern** (lit) plays the steps while the song plays, from the song's
start and round the loop. **Drag to Timeline**: drag it onto a track in the
arrangement and the beat is a clip there, which the drum grid opens to change
or vary it. Let go near a bar line (within a beat) and it starts on the bar. On the drums' own track, Play Pattern switches off, so the beat
isn't heard twice. Clips' notes play the pads, so beats can live in clips,
section by section.

On a track playing Kalibre Drums, the **drum grid** (Editor > Drums) has the
kit's pads for rows, with their names, and its Random puts every hit on one.

Every change in it is one undo step.

### Drum Pads

128 pads, one for each note, sixteen shown at a time. **Add > Kalibre > Drum
Pads**.

![Drum Pads: sixteen of the 128 pads, the map of all of them on the left, the kick chosen](guide/drum-pads.png)

**Which pad plays.** Each note plays its own pad: note 36 (C2) plays pad 36,
the kick in General MIDI. So a drum part from anywhere plays the right pads,
and every key of a keyboard has one. Pads are named for their note's drum
(Kick, Snare, Closed Hat...) or, outside General MIDI's drums, for the note
(C6); right-click > **Rename…** to call one what you like.

**The pads.** Sixteen at a time, four rows of four, the lowest note at the
bottom left. The narrow **map** on the left is all 128, a row of four a line,
the highest at the top: a pad with a sound is lit, a soloed one yellow, a
muted one dimmer, and the sixteen shown are framed. **Click or drag in the
map**, or **scroll** over the pads, to show others, a row at a time. The
pads shown and their notes are written above them. A pad lights as it plays.

**A sound on a pad:**

- **Drag a sound** from the Sounds tab (or the Finder) onto a pad. Several
  sounds from the Finder go on that pad and the ones above it.
- **Drag a plug-in** from the browser onto a pad, or **Plug-in ▾**: a drum
  synth plays that pad. Its window shows beside the pad's controls.
- **Choose a Sample…**, or **Random Samples**: a drum sound of its kind from
  your Sounds folders for each of the sixteen shown (a kick for the kick, a
  hat for the hats), told as the Sounds tab's **Drums** tells them. Pads
  with plug-ins keep them. Click again for others; **Undo** for the last.

**Click a pad** to hear it and choose it. Its controls are to the right:
its name and note, its sound, **Clear**, **Rename…**, **Volume** and **Pan**
(drag the knobs; double-click for 0 dB and the centre), **M** (mute), **S**
(solo: with any pad soloed, only soloed pads are heard; **Unsolo All** at the
top hears them all again), **Choke Group ▾** and, for a plug-in, **Sends ▾**
(the note it's sent each hit: C3 unless chosen). **M** and **S** are on
every pad too. Right-click a pad for all of these.

**Choke groups.** Pads in the same group (1 to 8) stop each other: the closed
hat stops the open one, as on a real kit. The three hats (42, 44, 46) are in
group 1 to start. The stopped sound fades out in 2 ms, so it never clicks.

On its track the **drum grid** (Editor > Drums) has a row for each pad with
a sound, named as it's named, and its Random puts every hit on one. Every
change in Drum Pads is one undo step; which sixteen are shown is kept with
the song.

### Clip Launcher

![A Clip Launcher track's launcher in the device rack: loops and a rendered riff, some on](guide/clip-launcher.png)

Not a place to build a song, as in Ableton or Bitwig: a grid of 8 × 8 clips that
**play over and over in time with the song while it plays**, and buttons to
choose which. It's a kind of track: **Track > Add Clip Launcher Track** (or
right-click a track or the empty space under them). The launcher is the
track's instrument and can't be removed or changed; **+ Add** puts audio
effects after it, as on any track. The track isn't armed or recorded into;
to get its sound onto a track as audio, bounce or record it as you would
any other.

**Putting clips in.** Drag onto a slot:

- a **sample**, from the browser's Sounds tab or the Finder (several at once
  fill the slots down the column);
- a **clip from the arrangement**: drag it down out of the arrangement onto
  the slot. A MIDI clip is **rendered to audio** through its track's
  plug-ins, as you hear it; an audio clip as it plays (its fades and
  warp). The clip stays where it was in the song. Choose the launcher's
  track first, so the launcher is showing: pressing the clip shows its own
  track for a moment, and the launcher comes back as the clip leaves the
  arrangement. Dropped on a slot that has a clip, it takes its place.

Or click an empty slot to choose a sound file.

**How long a clip is.** A sample's length in beats comes from its tempo, written
in its name ("Drums 120bpm") or heard in its hits; with neither, from the
song's tempo. A clip from the arrangement is exactly as long as it was. A
clip is stretched like tape to fill its beats at the song's tempo, so it
stays in time if you change the tempo (a loop recorded at another tempo
plays higher or lower). Right-click a clip > **Length** to change it.

**Choosing what plays.** Clips lit yellow play while the song plays.

| Click | Does |
| --- | --- |
| **A clip** | On or off. |
| **A column's number** (1, 2…) | All its clips on; if they're all on already, all off. Outlined yellow when some are on. |
| **A row's letter** (A, B…) | The same across the row. |
| Option-click **a number or letter** | Only that column or row plays: every other clip off. |
| Right-click a number or letter | **All On**, **All Off**, **Only This Column** (or Row). |
| Right-click a clip | **Choose a Sound…**, **Length**, **Volume**, **Show in Finder**, **Remove**. |

Every clip is **locked to the song's beats from bar 1**: a 4-bar loop starts
again at bars 1, 5, 9… So a clip switched on mid-song comes in at the right
place, as if it had been playing all along, and the loop range and jumps
keep it in step. Switching one on or off fades it in 5 ms, so it never
clicks; a line along a playing clip shows where in it the song is. When the
rack is short, a long name is cut short: rest the pointer on the clip to read it. When the
song stops, the clips stop. Each change is one undo step, and the clips and
which are on are saved with the song.

**Exporting.** An export has the clips that are on, exactly as they play
with the song, and not those that are off. Which are on is a setting, not a
performance: switching clips while the song plays isn't recorded, so the
export has whichever are on when you export. The launcher's clips don't
make the song longer: an export ends at the bar after the last clip in the
arrangement, or at the end of the loop range when it's on. For a song made
only in the launcher, set the loop range to how long it should be. With
**Record the Tail**, the launcher stops at the end and the rest rings on.

### The Container

![The Container: three plug-ins, one on a band, one on the sides](guide/container.png)

Each plug-in in it has:

- **On**, and **S** (solo: with any soloed, only those play);
- **Stereo / Mid / Side / Mono**: what it hears and changes (Mono: both
  sides as one, and one sent back);
- **a band** (low and high edges; double-click for none): it changes only
  those frequencies;
- its own **Volume** and **Pan**.

Click a plug-in's name to see its window beside the list: the Container
takes that plug-in's size, so it's always shown whole (a plug-in just added
is the one shown). Its **⋯** menu: Show Its Window, Replace…, Move Up, Move
Down, Remove.
**Match Loudness** brings what goes out to the loudness of what came in.

### The Multiband

![The Multiband: four bands, plug-ins on two](guide/multiband.png)

**2 Bands**, **3 Bands** or **4 Bands** along its top. The picture shows the
sound coming in; **drag a handle** between two bands to move where one ends
and the next begins (they never pass one another). Each band has **On**,
**S** (solo), its **volume** (double-click for 0 dB) and up to four
plug-ins: click **Add Plug-in…**, click a plug-in to open its window,
right-click it for Show Its Window, Replace…, Remove. With nothing in it, the
sound is untouched. [More in DEVICES.md](DEVICES.md#multiband).

### Stereo Split

![Stereo Split: Left, Middle, Right, with plug-ins on two parts](guide/stereo-split.png)

Splits the sound by where it sits between the speakers, with up to four
plug-ins on each part. Click along its top:

- **Left, Middle, Right**: every frequency goes to the part it sits in. Drag
  the two **edges** on the picture (their round handles) to widen or narrow
  the middle; they never pass one another. In this split the sound is 43 ms
  later (2048 samples at 48 kHz), always, and Kalibre lines everything else
  up with it.
- **Middle and Sides**: what both speakers share, and what differs between
  them. Middle keeps the same plug-ins in both splits.

![Stereo Split: Middle and Sides](guide/stereo-split-sides.png)

The picture is a **vectorscope**: the middle straight up, left and right on
the diagonals, louder further out. Grey dots are the sound itself; coloured
dots are its frequencies, low (rose) to high (violet), each where it sits.
Each part has **On**, **S** (solo), its **volume** and its plug-ins, as in
the Multiband. With nothing in it, the sound is untouched.
[More in DEVICES.md](DEVICES.md#stereo-split).

### The Note Splitter

![The Note Splitter's panel](guide/note-splitter.png)

Play a four-note chord on one track and the top note goes to the violins,
the next to the violas, and so on. **+** and **-** set how many outputs (1 to
16); choose a track for each, or **New Tracks** makes them under this one.
The chord still plays on its own track too.

---

## 10. The Mixer

Press **X** for the mixer.

![The mixer](guide/mixer.png)

Each strip, top to bottom:

| Control | Does |
| --- | --- |
| **Pan** | The knob at the top. Double-click for the centre. The pan law is constant power, 0 dB in the middle. |
| **Front to Back** | In a surround mix (Track > Mix Format). |
| **M**, **S** | Mute, solo. |
| **Ø** | Invert the polarity. |
| **Mono** | Both sides play the two mixed together (on the Cue track: heard only, exports stay stereo). |
| **1 2 3 4** | The track's versions: click to play one (the lit one plays). Shift-click to switch every chosen track. |
| Sends | A small knob for each send. |
| The fader | Volume, in dB underneath. |
| Meters | Peak and RMS, beside the fader. |
| **CPU** | The track's share of the load. |

The tracks scroll; the **Master** strip, and the Cue track's after it, stay
in sight at the right however many tracks there are. The **Loudness** panel
beside the master: Momentary, Short-term and
Integrated loudness (LUFS), Range, True Peak and Correlation. **Reset**
starts measuring again.

![Versions in the mixer, and the Cue track after the master](guide/mixer-versions-cue.png)

### Surround

**Track > Mix Format**: Stereo, Quad, 5.1 or 7.1. Pan places a track left to
right; **Front to Back** from front to back. A mono sound comes from one place;
a stereo one keeps its left and right, either side of it. With **Mono** on, any
sound comes from one place.

WAV, AIFF and FLAC exports have every channel. An MP3 has two, so the mix is
folded down to stereo in it, and Kalibre says so. Loudness, on the master and in
an export, is measured over every speaker but the LFE, as broadcasters do.

Plug-ins on the master and on folders work on the front left and right only: to
have one on everything, put it on each track.

---

## 11. Recording

### Arming

| On the arm button | Records |
| --- | --- |
| Click (red) | Audio, from the track's audio input. |
| Right-click (blue) | MIDI: what the instrument is played, arpeggiators and MIDI effects included. The track's own clips, playing as you record, aren't recorded again. |
| Shift-click (half and half) | Both. |
| Shift-right-click ("In") | MIDI as it comes in, before any plug-in. |

The same in **Track > Arm for Recording Audio / MIDI / Audio and MIDI /
MIDI Input**.

### Recording

Press **R** (or ● Record). Recording adds clips; it never removes what's
there. **Loop** on: one take each time round. **Punch** on: only inside the
punch range (**Transport > Set the Punch Range to the Loop**). **Count-in**
plays a bar of clicks first; the take starts where you started recording,
after them. While it records, the take grows on each armed track, from where
recording started to the playhead (red for audio, blue for MIDI). The **Metronome** (**Click**) has an accent and
subdivisions (Transport > Metronome Clicks: beats, or beats in 2, 3 or 4).

A take lands where you played it: the sound card's delay, and that of any
plug-in that makes the song come late, are taken off, for audio and for MIDI.

Everything Kalibre records is 32-bit float WAV.

If a take's file can't be made, nothing starts recording and the message line
says where Kalibre tried. If the disk fills while you record, you're told
while there's still time to stop; what was recorded before that is kept. If
the disk can't keep up for a moment, that moment is silent and the rest of the
take stays in time.

**Transport > Record at Half Speed** plays the song at half its tempo while
you record (MIDI only): play a fast run slowly, and it plays back at full
speed, on the beat. The tempo comes back when you stop.

![Recording at half speed: the tempo shows 42 while it records, 84 again after](guide/record-at-half-speed.png)

**Transport > Quick Sample Record** records what you play on an armed
instrument as audio: when you stop, the take is played through the track's
plug-ins and kept on the track as audio instead of notes.

### Capturing what you just played

Kalibre is always listening.

- **Capture MIDI** (⇧⌘R): what you last played on a MIDI keyboard becomes a
  clip, back to a pause of three seconds. Where it was played if the song was
  playing; otherwise at the cursor.
- **Capture Audio (the Last 30 Seconds)**: from an armed or monitored track,
  at the cursor.

### Comping takes

![A vocal recorded three times, its takes shown](guide/takes.png)

Each pass round the loop is a take. Track menu > **Show Takes** opens a lane
for each under the track.

- **Drag across a take's lane** to use that take there.
- **Click** a take's clip to use all of it.
- Right-click a take lane: **Use This Take Everywhere**, **Delete This
  Take**, **Flatten the Comp** (into ordinary clips), **Hide Takes**.

Joins between takes get a short fade.

### The Summing track

Track > Add Summing Track, then arm it: it records the master as you play,
from where recording starts, sample for sample.

---

## 12. Automation and Modulation

### The last touched control

Kalibre remembers the last control you moved by hand: a plug-in's parameter,
a fader or a pan knob. The Automation menu works on it:

- **Automate (its name)**: a lane for it under the track.
- **Modulate (its name)**: LFO, ADSR Envelope, ADR Envelope, Envelope
  Follower, or Wavetable (draw it with the mouse, or load a sample as the shape).
- **MIDI Learn (its name)…** (⌘L): move a knob on a MIDI controller and it's
  mapped. **MIDI Mappings** lists them; choose one to forget it.

### Lanes

Right-click a track's lane: **Show Volume Automation**, **Show Pan
Automation**, any other parameter, or **Automate the Last Touched Control**.
Click in a lane to add a point; drag points; the Draw and Line tools draw
shapes. Right-click a lane: **Paste Here**, **Hide This Lane**, **Delete This
Lane**. Every lane is followed sample by sample.

### Modes

Automation > **Mode** (or the track menu > Automation):

| Mode | Does |
| --- | --- |
| **Off** | The lanes are ignored. |
| **Read** | The lanes play. |
| **Touch** | While playing, moving a control writes; letting go returns to the lane, from there. |
| **Latch** | Like Touch, but keeps writing the last value after you let go. |
| **Write** | Writes everything while playing. |
| **Trim** | Moves the lane's shape up and down by your hand, keeping the shape. |

### Modulators

![Modulators in the device rack: an LFO, an ADSR envelope, a Drawn Wavetable and a Random Shape](guide/modulators.png)

**+ Add > Kalibre > Modulators** adds one to the chosen track: **LFO**,
**ADSR Envelope**, **ADR Envelope**, **Envelope Follower**, **Drawn Wavetable**,
or **Random Shape** (a Drawn Wavetable with a shape made by chance, a new one
each time you choose it).
(Or Automation > **Modulate**, which adds one already moving the last
touched control.) Modulators sit at the left of the device rack, one panel
each:

| Part | Does |
| --- | --- |
| **Its name ▾** | Click to change its kind: what it moves and its settings are kept. **Random Shape** gives it a new shape by chance (making it a Drawn Wavetable); choose it again for another, ⌘Z for the last. Also **On**, **Print to Automation** and **Remove**. |
| **⏻** | Off and on. Off, the controls it moved go back where they sat, and its shape is grey. |
| **×** | Removes it. |
| **Choose What It Moves** (or **→** what it moves) | Click: **Add the Last Touched Control**; any control of the track's plug-ins, a submenu for each plug-in; and, under **Stop Moving**, each one it moves, to let go of. Each is named with its plug-in ("Kalibre Synth: Cutoff"). |
| **Its shape** | A picture of how it moves. A Drawn Wavetable's is drawn on: drag across it with the mouse, or Shift-drag for a straight line. Each drag is one undo step. |
| **Shape** | An LFO's shape and Sync to the Tempo; what a follower follows; a wavetable's **Load a Sample as the Shape…**, Sync to the Tempo, **New Random Shape**, **Smooth the Shape**, **Start Again from a Sine** and **Flat Line**. |
| **Print** | Writes its movement into automation lanes, one for each control it moves, over the chosen clip, then switches it off so it isn't heard twice. Click a clip in the arrangement first. ⏻ turns it on again; ⌘Z takes the print back. |
| **The four knobs** (two by two) | An LFO or wavetable: **Rate** (or how many beats a cycle, synced), **Phase** (where in the cycle it starts), **Both Ways** (up and down from where the control sits, or only up) and **Amount**. An envelope: **Attack**, **Decay**, **Sustain**, **Amount**. A follower: **Attack**, **Release**, **Gain**, **Amount**. |

Each pushes a control up and down by an **Amount** from where it sits:

- **LFO**: six shapes (Sine, Triangle, Saw Up, Saw Down, Square, Random),
  free or **Sync to the Tempo**.
- **ADSR / ADR envelopes**, started by the track's notes.
- **Envelope Follower**: the level of this track or another.
- **Drawn Wavetable**: one cycle of any shape you draw with the mouse, or a
  sample's shape, played like an LFO.
- **Random Shape**: a Drawn Wavetable whose shape is made by chance (smooth
  waves, steps, ramps and holds), a new one each time you choose it.

**Printing** plays the modulator through the clip exactly as you'd hear
it: a synced LFO lines up with the bars, envelopes start on the track's own
notes. Where a lane was already drawn, the modulation moves it; outside the
clip the lane is untouched. An Envelope Follower can't be printed (it
follows sound as it plays).

---

## 13. Audio Editing

### The sample editor

Right-click an audio clip > **Edit Samples**, or choose it and press **E**.

![The sample editor](guide/sample-editor.png)

The waveform is in its track's colour, and as tall as the clip's gain makes it,
as in the arrangement. A clip that's Reversed is shown backwards, as it plays.

Drag across the waveform to choose a range, then:

| Button | Does |
| --- | --- |
| **Waveform / Spectrum** | The file as a waveform, or a spectrogram (pitch up, loudness as brightness). |
| **Normalise** | The clip's gain so its loudest peak is at -0.3 dB (the file isn't changed). |
| **Gain…** | The range louder or quieter. |
| **Silence** | The range silent. |
| **Reverse** | The range backwards. |
| **Fade In / Fade Out** | |
| **Invert** | The range's polarity. |
| **Remove DC** | Centres the waveform on zero. |
| **Strip Silence** | One clip for each stretch with sound in it. |
| **Quantise Audio** | Every hit onto the grid with warp markers. |
| **Zero Crossings** | Range ends, clip edges and cuts land where the waveform crosses zero, so there's no click (also Edit > Snap to Zero Crossings). |

Right-click the range: **Normalise the Range to -0.3 dB**.

Edits make a new 32-bit float file; the original is kept.

### Offline effects

Right-click an audio clip > **Offline Effects** > **Add** a plug-in. **Edit
Their Settings** shows their windows in the Devices tab; **Render** renders
the clip through them; **Back to the Original** undoes it.

---

## 14. Meters and Video

**Y** opens the Meters: a spectrum, an oscilloscope, a phase scope and a
tuner, on the master or the chosen track.

![The meters](guide/meters.png)

**File > Import… > Video…** puts a video on the timeline at the cursor, its
sound on a track of its own. The **Video** tab shows the picture, following
the playhead. **File > Remove the Video** takes it away.

---

## 15. The Browser

On the left of the window.

- **Wider or narrower**: drag its right edge (the three dots).
- **Shut**: keep dragging the edge left past its narrowest, and it shuts. A
  thin bar with three dots stays at the window's left edge.
- **Open**: drag that bar to the right, and the browser follows; or click
  the bar, and it opens as wide as it was.
- ⌘B (or View > Browser) shows and hides it too.

Five tabs, on one strip (on two when the browser's narrow). The accent
slides to the one you click. If you'd rather nothing moved, turn on **Reduce
Motion** in the Mac's System Settings > Accessibility > Display (on Windows,
turn off **Animation effects**): Kalibre follows it.

While the song plays, a note is a little lighter as the playhead passes over it,
in the piano roll, the drum, step and Euclidean sequencers and the
arrangement; a sample is lighter for as long as it plays, and its waveform
lights up where the playhead has just been. A muted track's aren't, nor those
a Solo leaves out.

| Tab | What's in it |
| --- | --- |
| **Plug-ins** | Every plug-in found, under **MIDI Effects**, **Instruments** and **Audio Effects**: click a heading to fold its plug-ins away (its arrow points right) and again to open it (down); Kalibre remembers which are folded. A plug-in with a picture shows it under its name ([below](#plug-in-pictures)); **Pictures** hides them all, names only, and shows them again. Search (what's found always shows, folded or not); drag one onto a track or into the rack; double-click to add it to the chosen track. Right-click: **Add to a New Track** (one undo step), **Add to the Chosen Track**, **Add to Favourites**, **Show in Finder**, **Show Picture in Finder**. **Scan** looks for new ones. The row under the search orders the list ([below](#ordering-plug-ins-and-patches)). |
| **Sounds** | Your samples and MIDI files, to hear and bring into the song ([below](#the-sounds-tab)). |
| **Audio** | The audio interface (**Output**, with **Test** to hear a second of tone, and **Input**, with its level meter), the channels in use in pairs, the sample rate (as high as the interface goes: 44.1 to 192 kHz) and buffer size; Kalibre remembers what you choose and opens it again next time. **Active MIDI Inputs**: every MIDI keyboard plugged in is listened to; untick one to stop listening to it until you quit Kalibre. **Bluetooth MIDI** (on the Mac) opens the Mac's own window for pairing a Bluetooth MIDI keyboard. **Use Every Core** (on unless you switch it off). |
| **Presets** | Saved presets for the chosen track's plug-ins, and under them your [track presets](#track-presets-and-tidy-by-name), there whatever's chosen: double-click to load one. Right-click: **Load**, **Load on a New Track** (its plug-in on a new track with it loaded, one undo step), **Show in Finder**, **Delete…**. |

The keys and the studio have windows of their own: **Help > Keys…**
([Section 20](#20-every-key-command)) and **File > Studio**
([Section 18](#18-sync-control-surfaces-and-scripts)).

![The browser's Plug-ins tab, with pictures](guide/browser-plugins.png)
![Instruments folded away](guide/browser-plugins-folded.png)
![The browser's Audio tab](guide/browser-audio.png)

### Ordering plug-ins and patches

The Plug-ins and Patches tabs have the same row of four as the Sounds tab,
under the search:

| Button | Does |
| --- | --- |
| **By Type** (**By Player** in Patches) | Headings for MIDI Effects, Instruments and Audio Effects, or for each player. |
| **By Developer** | A heading for each maker, A to Z ("Other" last, for those that don't say). Under each plug-in, what it is; under each patch, which player and library. Click a maker's heading to fold it away. |
| **★ Only** | Only your favourites. |
| **A to Z ▾** | The order under each heading: **A to Z**, **Z to A**, or **Shuffle** (**Shuffle Again** for another). In Patches, **As Each Library Lists Them** (the first, SINE's own order: Violins I, Violins II, Violas…); A to Z there goes library by library. |

**Favourites**: click the star at the left of a plug-in or patch to keep it
(it fills in); click again to let it go. Or right-click, **Add to
Favourites**. Kalibre remembers your favourites and how each tab is ordered.

A patch's developer: SINE's are Orchestral Tools', UVI's are UVI's; a
Kontakt library's is what Kontakt's list says, or else the folder its
library is in at the top of a drive (a library in "Music/Spitfire" is
Spitfire's). Searching finds patches by their developer too.

![Plug-ins by developer, two of them favourites](guide/browser-plugins-by-developer.png)

### The maps

**Map**, at the end of the search row in Plug-ins, Presets, Patches and
Sounds, opens what the tab holds as a map in a window of its own: plug-ins
with their pictures, presets and patches by name, sounds with their
waveforms. Things that belong together are close together: a maker's
plug-ins in a cluster, and the instruments' clusters in a galaxy; a
library's patches, and a player's; a folder's sounds, and the folder that's
in. From far off each is a star; closer, you can read them.

| To | Do this |
| --- | --- |
| Move | Drag, or scroll with two fingers. |
| Zoom | Pinch, or ⌘-scroll, or turn a mouse's wheel, or **−** and **+**. |
| See all of it | **Fit**, or 0. |
| Go somewhere from far off | Click it: the map flies there. Point at a star to read its name. |
| Choose one | Click it. A sound plays, if Auto-Play is on in the Sounds tab. |
| Use it | Double-click, or Return, as in the list: a plug-in goes on the chosen track, a patch on a new one, a preset is loaded, a sound goes on the chosen track at the cursor. Right-click for the list's own menu. |
| Find one | Type in **Search**: what's found stands out and the rest dims. Return goes to each in turn. |
| Go to the next one along | The arrow keys. |

The map's in the theme's colours (View > Theme Manager…), and follows the tab: with **By Developer** on, a galaxy for each maker;
with **★ Only**, just your favourites (they're the bigger stars). Esc or ⌘W
shuts it. To drag something onto a track, use the list: nothing can be
dragged from one window to another.

### Plug-in pictures

Each plug-in can have a picture of its window, shown in the Plug-ins tab
under its name, so you can see which is which at a glance. Click
**Pictures** (beside Scan) to hide them all and show names only; click it
again to bring them back. Kalibre remembers your choice.

Two ways to take them:

- **All at once**: in the Plug-in Manager, click **Take Pictures**. Every
  plug-in without a picture is opened in turn in a small window of its own,
  photographed once it has drawn (about a second and a half), and closed,
  then the next. The message line at the top of the Plug-in Manager counts
  them off; click **Stop Taking Pictures** to stop. To take some again,
  choose them in the list, right-click and choose **Take Their Pictures
  Again**.
- **One at a time**: click the camera button on a plug-in's panel in the
  rack. Its window is shown at its own size for a moment, photographed, and
  put back. Do this after changing how a plug-in looks (a new skin, a bigger
  size), and the browser shows the new picture at once.

A plug-in's VST3, AU and CLAP share one picture. The pictures are kept in
Kalibre's library, in **Plug-in Pictures** (Application Support/Kalibre on
the Mac, AppData\Roaming\Kalibre on Windows, ~/.config/Kalibre on Linux),
one PNG each, named for the maker and the plug-in, only as big as the
browser shows it (pictures taken before shrink the first time they're shown).
Only the pictures on screen are held in memory: a folded heading, another
tab or a shut browser holds none. A plug-in without a
window of its own gets no picture. If a plug-in closes Kalibre while its
picture is being taken, Take Pictures leaves it out from then on.

On the Mac, the first picture may make macOS ask whether Kalibre may record
the screen: Kalibre only reads its own windows, and the pictures work for
most plug-ins either way.

### The Sounds tab

Every sample and MIDI file in the folders you chose, to hear, mark as
favourites and bring into the song.

![The Sounds tab, in folders, a loop chosen](guide/sounds.png)

**The folders.** The first time Kalibre opens it asks which folders to look
in; **Kalibre > Library Folders…** (or **Folders…** in the tab) adds one
(**Add Folder…**), takes one out (**Remove**: its files aren't touched), or
looks through them all again (**Look Again**). Kalibre looks through them
by itself once, as it opens: a sample saved while it's open is listed after
**Look Again**, or the next time Kalibre opens (switching to another app and
back doesn't look again). Only files Kalibre can play
are listed: WAV, AIFF, FLAC, Ogg, MP3, AAC and ALAC (M4A, CAF), and MIDI.
Each file is read once; after that only new and changed files are, so
opening Kalibre doesn't wait. The line under the buttons says how far a scan
has got ("Reading new sounds: 1,200 of 50,000…"; "Checking 500,000 sounds for
changes…" while it only looks at the ones it knows), or how many sounds there
are. A big first scan is saved every 50,000 sounds, so quitting part-way
loses at most those: the next time, it carries on from there. With tens of
thousands of sounds the list is opened in the background as Kalibre starts
("Opening the sound list…").
A card or drive that isn't connected keeps its place: its sounds are hidden,
and back again without being read anew once it's connected and looked
through.

| Control | Does |
| --- | --- |
| **Folders** | The sounds in their folders. Click a folder to open or shut it. |
| **All Items** | Every sound in one list, without folders. |
| **★ Only** | Only favourites: sounds and folders with a star, and everything inside a favourite folder. |
| **Drums ▾** | Only drum sounds (**All Drums**), or one kind: **Kicks**, **Snares**, **Claps**, **Hats**, **Toms**, **Cymbals**, **Rims**, **Shakers**, **Percussion**. **All Sounds** shows everything again. [How a drum is told](#how-a-drum-is-told). |
| **A to Z ▾** | The order: **A to Z**, **Z to A**, **Longest to Shortest**, **Shortest to Longest**, **Slowest to Fastest**, **Fastest to Slowest** (sounds whose tempo isn't known last), or **Shuffle** (within each folder, or the whole list in All Items). It stays shuffled the same way until you choose **Shuffle Again**. |
| **Sync** | Previews play at the song's tempo. MIDI always; a sample when its tempo is known: written in its name ("Drums 96bpm", "BPM120"), in the file (an ACID WAV), or heard in a loop (below). While the song plays, a preview starts exactly on the next beat. Off: everything as it was made. Switched while a sound plays, it changes at once, carrying on from where it was. |
| **Auto-Play** | On: choosing a sound plays it. Off: choosing (a click, ↑ or ↓) is silent; click the chosen sound's picture at the top to hear it, and again to stop it. Right-click > **Play** works too. Remembered. |
| **Folders…** | The Library Folders window. |
| **Search** | At the top of the browser: only sounds whose names hold what you type. |

#### How a drum is told

![Drums: three drum sounds, each with its kind; the breakbeat left out](guide/sounds-drums.png)

A drum sound is **short** (three seconds at most; a cymbal eight), and
**shaped like a hit**: it starts at once, rises in a few milliseconds and
dies away. Its **kind** is read from its **name** ("Kick 05", "BD_808",
"Snare_Tight", "HH Closed", "OHH", "Crash 1"), or failing that its
**folder's** ("Kicks/Punchy 01"). Words that say it isn't a drum rule it out:
Loop, a tempo ("120bpm"), Fill, Pad, Vocal, Chord, Bass (but not Bass Drum),
Riser, and a folder named for loops or pads.

When neither its name nor its folder says, Kalibre **hears** its kind: low
and dull, a kick; pitched in the middle, a tom; very bright and short, a
closed hat (longer, an open hat; longer still, a cymbal); bright, a snare.
Those show "(Heard)" after the kind, as "Snare (Heard)". Each sound's kind is
in its line under its name.

The first time Kalibre opens after this change, it reads the first seconds of
every sound once more to hear its shape (not all of it again).

At the top, **the chosen sound**: its name, length, format and tempo, and
its waveform, or its notes for MIDI, with the playhead as it plays. For a
sample, a second line says what the scan heard in it:

- **How loud**: its loudness in LUFS, measured as streaming services do; a
  sound too short to measure that way (under about half a second) shows its
  **Peak** in dB instead.
- **Its note**: the pitch it plays, as the piano roll names it (middle C is
  C3), with how many cents off, "A2 -12". **No One Note** for drums, chords
  and noise.
- **Its tempo**: when its name and file don't say, it's heard from how its
  hits repeat. A loop cut to whole bars at that tempo is known exactly (**Tempo
  Heard (a Loop)**), and Sync stretches it; otherwise the tempo is shown as
  "about 128 BPM" and the sample isn't stretched, since a guess could be twice
  or half.

All of it is kept in Kalibre's own folder (Library Index.json), so the next
time Kalibre opens it's there at once; a file is only listened to again when
it changes.

**Hearing sounds**

| Do | To |
| --- | --- |
| Click a sound | Hear it (with Auto-Play on). MIDI plays through Kalibre Synth. |
| ↑ / ↓ | Choose the sound above or below, and hear it. |
| ← / → | Shut or open a folder (← on a sound goes to its folder). |
| Return, or double-click | Put it on the chosen track at the cursor. |
| Click ☆ | Make it a favourite (★); click again to take the star away. |

**Bringing a sound into the song**

| Do | To |
| --- | --- |
| Drag it onto a track | It goes where you drop it; onto empty space, a new track. |
| Right-click > **New Track with Kalibre Sampler** | A sample: a new track with Kalibre Sampler, the sample loaded in it, to play from the keys. A MIDI file: the notes, with an empty sampler. |
| Right-click > **New Track with Kalibre Synth** | A MIDI file: a new track with Kalibre Synth and the notes at the cursor. |
| Right-click > **New Track with the Sample** | The sample as a clip on a new track, at the cursor. |
| Right-click > **Put on the Chosen Track at the Cursor** | |
| Right-click > **Put on the Chosen Track, Split at Transients…** | Asks how sensitive, then the sample as a clip for each of its hits, side by side at the cursor. |
| Right-click > **Play** | Hear it, whether Auto-Play is on or not. |
| Right-click > **Add to Favourites**, **Show in Finder** | |

Each of these is one undo step. Right-click a folder to make it a favourite
or show it in the Finder.

![All Items, shuffled, a MIDI file chosen](guide/sounds-shuffled.png)

### The Plug-in Manager

**Kalibre > Plug-in Manager…**, in a window of its own.

![The Plug-in Manager](guide/plugin-manager.png)

| Control | Does |
| --- | --- |
| Search, sort | By name, maker, kind or format. |
| **All Kinds**, **MIDI Effects**, **Instruments**, **Audio Effects** | Every plug-in, or one kind (an instrument that sends MIDI shows under MIDI Effects too). |
| **Scan for New Plug-ins** | Plug-ins installed since the last scan, each opened in a helper; ones uninstalled since are taken off the list (Kalibre does that as it opens, too). |
| **Scan Again** | The chosen ones again, as if new: for one that crashed and has been updated since. |
| **Turn Off** | Leave them out of the browser and the menus, and never load them. |
| **Turn On** | Back on. One that crashed or hung is scanned again first. |
| **Show in Finder** | The plug-in's file. |
| **Only Turned Off** | Just those, each with why: crashed, hung, couldn't open, or turned off by hand. |
| **Take Pictures** | A picture of every plug-in that has none yet, for the browser: each opened in a window of its own for a moment, photographed and closed ([Plug-in pictures](#plug-in-pictures)). Right-click chosen ones > **Take Their Pictures Again**. |
| **Random Settings Report…** | Every control of every plug-in, each marked **random** (a plug-in's Random may change it) or **kept**, and why, in a file on your Desktop (Kalibre Random Settings Report.txt). Each plug-in is opened in a helper, so it takes a few minutes; the message line shows how far it's got. |
| Right-click > **File As** | MIDI Effect, Instrument or Audio Effect, by hand. |

An instrument that also sends MIDI (Riffer, Scaler) is listed under MIDI
Effects too.

Uninstall a plug-in and it leaves the list the next time Kalibre opens (the
message line at the top says which). One on a drive that isn't plugged in
stays: it's only away.

---

## 16. Orchestral Tools

### Articulation maps

An articulation map says which keyswitch plays which articulation (legato,
staccato, pizzicato), and how many milliseconds late each one speaks, so
Kalibre can play it early by that much.

- **Track > Articulation Maps > New Articulation Map…** makes a map with six
  string articulations to start from. Its submenu edits each one's name,
  keyswitch and delay, or **Add an Articulation**.
- **The articulation lane** in the piano roll gives each note its
  articulation.
- **Velocity ▾ > Articulation Map** in the piano roll chooses the track's map,
  from the song or from the library.

**Articulations by length**: with a map on the track, the piano roll's bar has
**By Length**. Click it (it lights) and every note you haven't given an
articulation plays one by how long it sounds, as it plays:

| The note | Plays |
| --- | --- |
| Very short (up to about 0.15 s) | Staccatissimo or spiccato |
| Short (up to about 0.35 s) | Staccato |
| Middling (up to about 0.7 s) | Tenuto, détaché, marcato or portato |
| Long | Sustain |
| Running into the next note of a line | Legato (a chord's notes play sustain) |

The lengths are in seconds, so a quaver at a slow tempo can be a long note.
The map's articulations are found by their names ("Spiccato", "Stacc",
"Sus", "Leg"...); if the map has nothing for a length, the nearest it has
plays. Pizzicato, tremolo, trills, harmonics and effects are never picked.
An articulation you give a note yourself always wins. The picks show in the
articulation lane outlined; yours are filled. Nothing is written into the
notes: click **By Length** again and they play as they were. Kept with the
track.

![By Length on: the violas' chords outlined Sustain, the run's short notes spiccato](guide/by-length.png)

**SINE makes its own map**: when you add SINE Player to a track, the track
gets an articulation map from SINE itself, named after the instrument
("Celli (SINE)"): every articulation SINE has for it, in SINE's order, with
the keyswitch SINE uses. Choose another instrument in SINE's window and the
map follows within a couple of seconds; the message line says so, and
⌘Z puts the old one back. With several instruments in one SINE, each one's
articulations are on its own channel. A map you chose yourself is never
replaced.

### Every patch, a click from a track

The browser's **Patches** tab lists every patch of SINE Player, Kontakt and
Engine Player on your Mac, and every UVI soundbank, each player under its own heading (click a
heading to fold it away). Under each patch's name is its library. Type in
**Search** to find patches by any words in their name, library, bank or
developer: "violins legato", "albion gut". Order them by developer, keep
favourites with their stars and show only those, as in the Plug-ins tab
([Ordering plug-ins and patches](#ordering-plug-ins-and-patches)).

![The Patches tab](guide/patches.png)

- **+ Track**, or a double-click on a patch: a new track after the chosen
  one, named after the patch, with its player on it and the patch loaded.
  You don't have to open the player. The message line says when the player
  has it; for SINE, the track's articulations come from SINE too. ⌘Z takes
  the track away.
- Right-click a patch: **Add to a New Track**, **Add to Favourites**, or show its file in Finder.
- **Look Again**: read the players' lists again, after installing or
  removing libraries. Until you do, the patches found before are shown, at
  once, in a new version of Kalibre too, just as your plug-ins are.

**A patch's articulation map**: link a patch to one of your Cubase
expression maps once, and every track you make with it gets that map, with
**By Length** on, so its notes play the right articulations straight away.

- Kalibre finds Art Conductor's maps by itself (a folder like "Art
  Conductor Cubase" in Downloads, Documents or Music). For other maps,
  right-click any patch, **Maps Folders > Add a Maps Folder…**.
- Right-click a patch, **Articulation Map**: Kalibre's guesses, the best
  first (from the patch's own library only), **Choose a Map…** for any map
  file, or **None**. A linked patch shows "Map: …" under its name.
- **Link This Library's Maps…** lists Kalibre's guess for each of the
  library's patches that has no map yet, ✓ where it's sure. **Link the Sure
  Ones** or **Link Every Guess**; change any of them later with a right-click.
- The links are kept for every song. A library's settings (Track > Library
  Settings) still set its delay and range, but the patch's own map wins.

Kontakt loads a patch the first time by dropping the .nki on its window
(the one in the track's devices, or one opened out of sight when there's
none), which takes a few seconds; after that, the same .nki loads at once.
The message line says whether Kontakt took it.

**A track named after its Kontakt instrument** can fill itself. Another
program's DAWproject often says a track has Kontakt but not what's in it. Switch
such a track's plug-ins on (**Track > Activate Plug-ins**, or Activate on Kontakt itself),
and Kalibre finds the instrument of that name in the Patches tab's list and loads
it, one track after another. With **Load Instruments Only When Needed** on, a
track that waited unloaded does the same when you choose it.

- It's the library's own instrument, without changes you'd made to it elsewhere.
- Capitals and punctuation don't matter, but the whole name does.
- When two libraries have one of that name, Kalibre goes by the folders the track is in: one
  named after the library decides it. Otherwise it's left empty.
- The message line names what wasn't found. After installing a library, click **Look Again** first.
- A Kontakt with an instrument in it is never touched.
- The first load of each works on the Mac only, for now, as below.

**An empty SINE Player fills itself the same way**, by its track's name. It's quicker than
Kontakt, so it happens as you open or import a DAWproject too, as well as when you
switch SINE Player on or choose a track that was waiting unloaded. If the name isn't in the Patches tab, or is in more than one
library, SINE Player stays empty and the message line says so when you switch it on. The
same goes for a library whose samples aren't on the computer: download it in SINE (or connect its drive), then switch the track's SINE Player
off and on.

**An articulation made of others can arrive empty** ("Sustains + LEG" in some DAWproject files): the
file doesn't say which ones it's made of. SINE Player then starts on its first articulation with
samples, "Sustains vib + LEG" for one, so the track isn't silent. Choose another in SINE's window.

Engine Player's patches come from Engine's own list of its libraries; a
library on a drive that isn't connected is left out, and the message line
says so.

Under **UVI** are your soundbanks (the .ufs files in UVI Portal's folder),
not each preset inside them: a soundbank keeps its presets' names to itself.
**+ Track** puts Falcon on a new track named after the soundbank, with its
main preset (the one with the soundbank's own name, when it has one). When
it hasn't, the message line says so: open Falcon, and its browser is already
showing that soundbank's presets; double-click one.

### Loading an .nki without opening Kontakt (a test)

For a track whose instrument is Kontakt, **Track > Library Settings** has
three items to try, each asking for an .nki:

- **Load an .nki by Dropping It…**: Kontakt's window is opened where you
  can't see it, the .nki is dropped on it as Finder would, and Kalibre waits
  for Kontakt to load it (up to 30 seconds). What Kontakt then keeps is
  remembered, so the same .nki loads at once next time.
- **Load an .nki by Wrapping It…**: the .nki is handed to Kontakt as its
  settings, to see whether Kontakt takes it.
- **Load an .nki Both Ways, to Compare…**: Wrapping first, then Kontakt put
  back, then Dropping.

The message line says what each way did (and how big Kontakt's settings
were before and after). ⌘Z takes the load back. Dropping works on the Mac
only, for now.

### The Articulation Manager

**File > Articulation Manager…**, in a window of its own.

![The Articulation Manager](guide/articulation-manager.png)

| Control | Does |
| --- | --- |
| **Import…** | Cubase expression maps (`.expressionmap`), Logic articulation sets (`.plist`) and Reaticulate banks (`.reabank`) into the library. |
| **Import Folder…** | Every map in a folder and in the folders inside it, such as Art Conductor's (maker, then library). Each map keeps its folder: shown at the right of its row (the last part, the library, when it's long) and in the line above the list. Two maps of one name in different folders are two maps. Over 2,000 maps, Kalibre asks first. |
| **Search** | Maps by any words in their name or folder: "albion legato". |
| **Use on Track** | The chosen map on the chosen track. |
| **Remove from Library** | Songs that use it keep their own copy. |
| **Delay** | Each articulation's delay, kept in the library. |

In the piano roll's **Velocity ▾ > Articulation Map** menu, maps imported
from a folder are under a submenu for each folder: **Art Conductor >
Spitfire > Albion ONE >** its maps.

![A folder of maps imported](guide/articulation-folders.png)

### Fix Note Timings and Volume

Right-click a MIDI clip > **Fix Note Timings and Volume…**: Note Position &
Volume Fixer, built in. For sample libraries whose notes speak late or
unevenly.

![Fix Note Timings and Volume's question](guide/fix-note-timings.png)

Kalibre renders the track quietly, finds where each note is really heard and
how loud, and then:

- gives each note the **delay** that puts its sound on the grid (or **moves**
  the notes instead);
- evens out the **volume** within each articulation, with CC7, CC11 or
  velocity.

It's one undo step, and safe to run again.

### AutoCC

On a track named for an instrument AutoCC knows (Violin, Horn, Flute…),
click **Auto** on the editor bar: CC1, CC11, CC7 and CC21 are drawn as
AutoCC would play these notes.

---

### Library settings

Kalibre keeps settings for each sample library: its articulation map, its
delay (most libraries speak late, so a negative delay plays them early and
they land on the beat) and its range. When you add an instrument, the
library it matches (by the plug-in's name, its maker or the track's name) is
applied, and the message line says what changed. **Track > Library
Settings**:

- **Remember This Library's Settings…**: the chosen track as it's set up,
  under the library's name (its instrument's name is offered; change it to
  the library's: CSS, BBCSO, Spitfire Strings).
- **Apply Its Library's Settings**: to the chosen track now.
- **Bring In Shared Settings…** and **Share the Settings…**: one file to
  pass between musicians. A library brought in replaces the same one.

It starts empty: measure a library's delay with Fix Note Timings and Volume,
then remember it.

![Remember This Library's Settings…: −40 ms kept for Kalibre Synth](guide/remember-library-settings.png)

### Track presets and Tidy by Name

**File > Track Presets > Save the Chosen Tracks as a Preset…** keeps the
tracks as they're set up (instruments, effects, sends and their returns,
routing, delays, ranges), without their music; a folder brings everything in
it. Each preset in the menu adds its tracks after the chosen one.

Or **right-click a track > Save as a Track Preset…** (with several tracks
chosen, all of them). In any project, new or old, the browser's **Presets**
tab lists every one, marked **Track Preset**: double-click it to add its
tracks after the chosen one; right-click for **Load**, **Show in Finder** and
**Delete…**. Saving with a name you've used asks before it replaces the old one.

![A track preset in the browser's Presets tab](guide/track-presets-in-the-browser.png)

**Track > Tidy by Name** puts tracks named for orchestral instruments in
score order, each family (Woodwinds, Brass, Percussion, Keyboards & Harp,
Voices, Strings) in a folder of its own, which is the section's bus. Others
stay where they are. **Rename the Chosen Tracks…** names several at once,
numbered (Horn 1 to Horn 4); **Duplicate Several Times…** copies each chosen
track as often as you say, numbered on (Horn becomes Horn 1, its copies Horn
2, Horn 3).

**Track > Random Names for New Tracks** (off until you turn it on) calls each track you
add by two words, "Velvet Harbour" or "Quiet Comet", instead of "Track 5".

**Fill a folder by family**: name a folder for a family (**Strings**,
**Woodwinds**, **Brass**, **Percussion**, **Keyboards & Harp**, **Voices** or
**Choir**; "High Strings" or "WWs" work too), right-click it and choose **Move
the Strings Tracks Here** (or Brass, and so on). Every track that isn't in a
folder and is named for an instrument of that family goes into it, in score
order: Violin, Violins 1, Vln, Viola, Celli, Basses, Double Bass, High Strings…
A track called only "Bass" is left where it is (it may be a bass guitar);
"Basses" or "Double Bass" are strings. Tracks already in another folder stay
there. One undo step. The names are the Orchestration Helper's, its
abbreviations (Tpt, Hn, Bsn, Timps) and section names too.

![Right-click a folder named Strings: Move the Strings Tracks Here](guide/move-the-strings-tracks-here.png)

![The string tracks moved in, in score order; Bass, Flute and Lead Synth left as they were](guide/strings-tracks-moved.png)

![Saving the Strings folder as a track preset](guide/save-a-track-preset.png)

![Tidy by Name: Woodwinds, Brass and Strings, each a folder, in score order](guide/tidied-by-name.png)

![Rename the Chosen Tracks…: one name for the two horns, numbered in their order](guide/rename-the-chosen-tracks.png)

## 17. Songs, Files, Import and Export

### Saving, autosave and backups

- **Save** (⌘S), **Save As…** (⇧⌘S).
- An **autosave** every three minutes while there are changes: **File > Open
  an Autosave** lists the newest, each song's its own. One opens as the song
  it's of: **Save** puts it where that song is.
- After a crash, Kalibre asks **Restore unsaved changes?** if an autosave is
  newer than the song. **Don't Restore** leaves it in that menu.
- A **backup** every 15 minutes while it has changed, the newest 48 kept:
  **File > Open a Backup** (and **Show Backups in Finder**).
- Neither is made while recording: both wait until it stops. Audio goes onto
  the disk as it's played, but a MIDI take is only in the song once you stop,
  so on a long session stop now and then.
- If either can't be written (the disk is full, say), the message line tells
  you: save the song somewhere with room.
- **Templates**: **File > Save as Template…** (**Tracks and Plug-ins**, or
  **With the Music Too**); **File > New from Template**, or a click on one in
  the [Start Screen](#the-start-screen), starts from one.

### The activity log

Some record labels ask for evidence that a song was made by hand, not by an
AI song generator. Kalibre keeps a log of everything done in the song and
writes it beside the song, as **"<Song> Activity Log.txt"**, each time you
save. It's on unless you turn it off: **File > Keep an Activity Log** (a tick
shows it's on; choose it again to turn it on or off). The choice is kept for
every song.

Each line is when (the date and time) and what:

| Word | Is |
| --- | --- |
| **New**, **Open** | The song started or opened, and the Kalibre version. |
| **Edit** | A change you made, by the name Undo gives it: Add Note, Move Clips, Mix, Change Cutoff… |
| **AI agent** | A change an AI agent made (Section 21): kept apart from yours. |
| **Undo**, **Redo** | What was undone or done again. |
| **Play**, **Stop**, **Record** | Playing from a bar, stopping, and recording on which tracks. |
| **Message** | What the message line said: exports, recordings, imports. |
| **Save** | Saved, and how long music has been made in the song in all (the top bar's timer). |
| **Log** | The log turned on again after being off: nothing was kept in between. |

```
2026-11-25 14:02:11  Edit      Add Note
2026-11-25 14:02:15  Play      Played from bar 5
2026-11-25 14:02:31  Stop      Stopped at bar 9
2026-11-25 14:03:02  Save      Saved My Song (music made in it for 2:14:09 in all)
```

Saving only adds the lines since the last save; nothing already in the file
is changed. **Save As…** to a new name takes the log so far with it. What's
done after the last save, if Kalibre quits without saving, isn't written. An
autosave or a backup doesn't write it either; only a save does.

### Files and folders

- **Collect All Files and Save**: copies every file the song uses into its
  folder, for both versions of the song. Then the folder can be moved, or
  copied to another computer, and the song finds its audio.
- **Relink Missing Files…**: choose the folder they're in now (folders inside
  it are searched too). If more than one file has the name, or the only one is
  too short, Kalibre asks which it is: **Listen** plays the one chosen,
  **Use This One** takes it, **Skip** leaves it missing.
- **Archive the Project…**: the song and all its files, for both versions of
  the song, in one `.zip`, up to 4 GB. If audio is missing, Kalibre asks:
  **Find Them…**, **Archive Without Them** or **Cancel**.
- **Song Details…**: title, artist and the rest, written into WAV, AIFF, FLAC
  and MP3 exports.

### Import

**File > Import…** opens one window holding every import, in three groups,
as Export's does. Click one: the window closes and that import asks for its
files, as before. ⌘I still imports audio or MIDI straight away.

![File > Import…: every import in one window](guide/import-window.png)

| Group | Button | Takes |
| --- | --- | --- |
| Audio and Notes | **Audio or MIDI…** (⌘I) | WAV, AIFF, FLAC, MP3, OGG, MIDI. Audio is copied into the song's Audio folder as 32-bit float WAV. |
| | **MusicXML…** | `.musicxml`, `.xml`, `.mxl`: each part becomes a track, with the tempo and key. |
| From Other Programs | **A DAWproject as a New Song…** | A song from Bitwig, Studio One, Cubase or another program, as a new song: tracks, folders, returns, the mix, sends, tempo, time signatures, markers, clips, plug-ins by name, automation and warping. |
| | **Final Cut XML…** | Clips placed as they were. |
| | **DAWproject Tracks…** | Another program's song added to the one that's open: its tracks, folders and returns, with their clips, plug-ins, sends and automation, after this song's tracks. Choose several files at once (Shift- or ⌘-click) to bring them all in, one after another. With **Bring Them In Turned Off** ticked (beside it; ticked at first, and kept as you leave it), their plug-ins come in off: nothing loaded, their settings kept; choose tracks and **Track > Activate Plug-ins** to hear them. Unticked, they come in as they are. A Kontakt that comes in empty is given the instrument its track is named after when it's switched on. Either way they aren't chosen, so with **Load Instruments Only When Needed** on, an instrument with nothing to play waits unloaded until you choose its track. Its clips land on the same bars and beats; this song's tempo, key, markers and master stay (if the tempos differ, the message line says so: audio that isn't warped may not line up). Its returns come in as its own, even one with a name this song has. A folder this song already has by name, where it would go (Strings, or Strings > Divisi), takes its tracks: import several songs and their strings all land in one Strings folder, at its end. One undo step. The message line says how many plug-ins have no settings in the file: those open empty, and only the program that made the file can put their settings in it. |
| Video | **Video…** | `.mov`, `.mp4`, `.m4v`, on the timeline at the cursor. **Remove the Video** stays in the File menu. |

### Export

**File > Export…** opens one window holding every export, in four groups.
Click one: the window closes and that export asks what it asked before
(where the file goes, and for the mix, the two ticks below). Exports cover
the loop range when the loop is on, otherwise the whole song. ⇧⌘E still
exports the mix straight away.

![File > Export…: every export in one window](guide/export-window.png)

| Group | Button | Makes |
| --- | --- | --- |
| The Mix | **The Mix…** (⇧⌘E) | WAV, AIFF, FLAC or MP3 (320 kb/s), by the name you give it. It asks the bit depth: 16, 24, or 32-bit float (WAV; AIFF and FLAC are 24 at most), with dither where it's fewer bits. The whole song is from the start to the bar line after the last clip (the loop, when it's on). |
| | **For Streaming (-14 LUFS)…**, **For Apple Music (-16 LUFS)…**, **For Broadcast (-23 LUFS)…** | The mix, made as loud as that. |
| Tracks and Notes | **Every Track…** | A file per track (stems); none for a track with nothing to play. A file from an earlier export stays where it is, and the message names it. |
| | **MIDI…** | A MIDI file: every track's notes as they're played, with controllers, pitch bend, pressure and programs, and the tracks' names. Muted notes stay out. |
| | **MusicXML…** | For Dorico, MuseScore, Sibelius or Finale. Beside it, **Clean Up MusicXML's Timing** (below). |
| For Other Programs | **A DAWproject…** | For Bitwig, Studio One and others but Cubase: tracks, the mix, clips, plug-ins with their settings (VST3), automation, tempo and markers. Only the versions playing go, of the song and of each track; to take another across, choose it and export again. The message line says what couldn't go, and the sample rate to set in the other program: the file can't, and Studio Pro always opens one at 44.1 kHz (Session > Session Setup). Kalibre opens it again just as it was, without the versions left out. In Bitwig, check your fades if the song's tempo changes: it takes their length at the song's first tempo. |
| | **A DAWproject for Cubase…** | The same, written the way Cubase reads it: a loop arrives as a clip each time round, and a master with a level, plug-ins or automation as a folder, **Master**, round all the tracks. |
| | **Final Cut XML…** | The audio clips, for Final Cut, Resolve, Premiere or Logic. |
| In One Go | **Several at Once…** | Tick what you want (The Mix as WAV, The Mix as MP3, Every Track as WAV, The MIDI, The Mix at -14 LUFS, and the two below) and choose a folder. The Mix at -14 LUFS is a file of its own, "(-14 LUFS)" after the song's name; if its peaks would go over -1 dBTP first it stays quieter, and the message says how loud it is. |
| | **The Export Queue…** | The exports you make each time, kept with the song (below). |

**Cancel** (or Esc) closes it with nothing exported.

While a file is written, the message line counts up ("Exporting… 42%"). If
the disk runs out of room, you're told, and no half-written file is left. A
file being replaced stays as it was until the new one is whole.

If audio that would be heard is missing, nothing is exported and the message
line names it: **File > Relink Missing Files…**, or mute its clips.

An export in 16 or 24 bits, or MP3, whose mix goes past full scale is cut
off there: the message line says so, and by how much. Turn the master down,
or export at 32-bit float, which keeps it.

The file has the audio device's sample rate. When that isn't the song's, the message line says both.

Exporting the mix or every track first asks the bit depth and two more things, as you left
them last time:

| Tick | Does |
| --- | --- |
| **Record the Tail** | After the end, nothing new starts playing, and whatever is still sounding (a synth's release, a reverb, a delay's echoes) is recorded until it falls silent, then the file ends (at most 30 seconds on). A note held past the end is let go at the end. Off: the file stops exactly on the end. On unless you turn it off. |
| **Export the Second Pass** | The range (the loop, or the whole song) is played through once without being recorded, then recorded the second time through. What rings past the end, the reverb and echoes of the last bar, is then heard at the start, as it is when the loop goes round: a loop that loops without a gap or a jump. The file is still exactly as long as the range. |

Both together: the second pass, then its tail.

![Export the Mix asks first: the bit depth, Record the Tail and Export the Second Pass](guide/export-question.png)

---

### The export queue

**File > Export… > The Export Queue…** keeps the exports you make each time with the song.
Its window stays one size and its buttons stay where they are, however long
the queue: the list scrolls.

![The export queue](guide/export-queue.png)

When they're done, a window says if there's something to know about any of them: a mix that
clips, or one its peaks kept quieter than the loudness you asked for. The notation is every track with notes, whatever's chosen.
**Add an Export…** (a name, what, the format, bit depth, range and loudness),
then **Export Everything…** into a folder, every time it changes. What:

- **The Mix**, **Every Track**, **The MIDI**, **The Notation (MusicXML)**.
- **Stems That Add Up to the Mix**: each track without the master's effects,
  and one more file, **The Rest (Master and Shared Effects)**. Played
  together, they're the mix exactly (32-bit float WAV). A track with nothing
  in it isn't a file of its own. Each track with a plug-in is played once for both, so one that never plays twice the
  same adds up too.
- **A Seamless Loop of the Loop Range**: what rings on after the loop's end
  is folded back into its start, so the last sample runs into the first,
  with loop points in the WAV; and the range with its tail beside it, for
  game middleware that joins them itself.

**Clean Up MusicXML's Timing** (on, in File > Export…, beside MusicXML…): MusicXML is written beat by beat
as straight notes or triplets, whichever you played nearer, with the CC1
line's dynamics and hairpins. Off, notes are squared to 1/32s as before.

## 18. Sync, Control Surfaces and Scripts

**File > Studio > Sync and Control Surfaces…** opens the **Studio** window,
a window of its own (it scrolls; ⌘W or Esc closes it). Its settings belong to
this Mac, not to a song.

![The Studio window](guide/studio.png)

- **Sync**: MIDI clock and Song Position out, MIDI timecode out, follow
  another machine's clock, chase MTC, MIDI Machine Control in and out,
  **Ableton Link**, and the Mac's **network MIDI** session.
- **Control surfaces**: **Mackie Control** and **HUI** (choose their ports),
  and **OSC**.

A port you chose that isn't plugged in now says **Not Plugged In**: it's still
chosen, and used again once it's back (**Look Again** finds it).

Everything each one does is in [CONTROL.md](CONTROL.md).

**Scripts**: Lua scripts in the **Scripts** menu. **Show the Scripts Folder**
is where they go; **Add the Example Scripts** copies Kalibre's examples
there. How to write them: [SCRIPTING.md](SCRIPTING.md).

### AI agents (MCP)

An AI agent, such as Claude, can work in Kalibre with you: look at the song,
make tracks, add plug-ins and turn their knobs, write clips and notes, play
and stop, export. It talks to Kalibre through MCP (the Model Context
Protocol), which Claude Desktop, Claude Code and many other agents speak.

1. **File > Studio > AI Agents…** opens the Studio window at **AI Agents
   (MCP)**. Tick **Let AI Agents Control Kalibre**. Under it, it says
   **Listening on this Mac, port 47100**.
2. Tell the agent where Kalibre is, once:
   - **Claude Desktop**: click **Copy Setup for Claude Desktop**. In Claude
     Desktop, choose **Settings > Developer > Edit Config**, paste it into
     the file (if it already has an `"mcpServers"` section, put the
     `"kalibre"` part inside that one), save, and open Claude again.
   - **Claude Code**: click **Copy Command for Claude Code**, paste it into
     Terminal and press Return.
   - **Anything else**: point it at `http://127.0.0.1:47100/mcp`, or have it
     start Kalibre with `--mcp` (what the setups above do).
3. Ask it for things: "make a bass track with Kalibre Synth and write a
   two-bar line in A minor", "put Pro-Q on the vocal and cut a bit at
   300 Hz", "loop bars 5 to 8".
   It can rebuild a whole template too: show it a screenshot of your
   template in another DAW, or a list of its tracks, and ask it to build it
   in Kalibre. It makes the folders, tracks, instruments, delays and sends in
   one undo step, puts them in score order if you ask, and saves it as a
   template.

   ![A template an agent built from a description: folders, tracks, sends to the Hall, each instrument's library delay](guide/template-built-by-an-agent.png)

Kalibre must be open for the agent to reach it. What you'll see:

- **Every change is one undo step**, named "Agent: …", and the message
  line says what the agent did ("AI agent: Add 2 Notes."), with **Undo**
  beside it. ⌘Z takes it back like anything you did. An agent turning
  a device's or plug-in's knob isn't an undo step.
- **Only this Mac**: Kalibre listens on 127.0.0.1, so nothing on the network
  can reach it, and a web page in your browser is turned away. Untick the box
  and no agent can reach it at all. It's off until you tick it.
- If **Port** is taken by something else, the message line says so: type
  another and press Return (then copy the setup again).

![The Studio window's AI Agents, switched on](guide/ai-agents.png)

Every tool an agent is given, and what it does: [AGENTS.md](AGENTS.md).

---

## 19. Every Menu, Item by Item

### Kalibre

| Item | Key | Does |
| --- | --- | --- |
| About Kalibre | | Which version of Kalibre this is, and its build (Version 1.1.0 (Build 974): the build is the GitHub Actions run that made it, the number its Actions list shows). What changed is in `docs/CHANGES.md`. It says Kalibre's licence (the GNU General Public License, version 3) and where its source is; **Licences…** opens Licences.txt, every library Kalibre is built with and its licence in full (in Kalibre.app's Resources on the Mac, beside Kalibre.exe or Kalibre on Windows and Linux). |
| Audio and MIDI Settings… | ⌘, | The browser's Audio tab. |
| Plug-in Manager… | | [Section 14](#the-plug-in-manager). |
| Library Folders… | | The folders the Sounds tab looks in ([Section 14](#the-sounds-tab)). |
| Quit Kalibre | ⌘Q | Asks to save first. Kalibre always ends within five seconds, even if a plug-in won't let go. |

### File

| Item | Key |
| --- | --- |
| Start Screen | |
| New | ⌘N |
| New Random Song | |
| Open… | ⌘O |
| Open an Autosave ▸ | |
| Open a Backup ▸ | |
| New from Template ▸ | |
| Save | ⌘S |
| Save As… | ⇧⌘S |
| Save as Template… | |
| Track Presets ▸ | |
| Articulation Manager… | |
| Studio ▸ Sync and Control Surfaces… | |
| Studio ▸ AI Agents… | |
| Collect All Files and Save | |
| Relink Missing Files… | |
| Archive the Project… | |
| Song Details… | |
| Keep an Activity Log | |
| Import… | (⌘I imports audio or MIDI straight away) |
| Remove the Video | |
| Export… | (⇧⌘E: the mix) |

### Edit

| Item | Key | Does |
| --- | --- | --- |
| Undo (what) | ⌘Z | Every gesture is one step, a knob turned on one of Kalibre's own devices too. Other makers' plug-ins have their own Undo. |
| Redo (what) | ⇧⌘Z | |
| Delete | ⌫ | The chosen notes, clips or range; with none of those, the chosen tracks (Undo brings them back). |
| Duplicate | ⌘D | |
| Split at the Cursor | ⌘E | |
| Snap to Zero Crossings | | Edges and cuts land where the waveform crosses zero. |
| Choose Every Note | ⌘A | |
| Quantise | Q | |
| Context Quantise | ⇧Q | Each beat to the grid it was played to: straight, triplet or dotted. |
| Legato | | |
| Humanise | | Small random changes in timing and velocity. |
| Join the Chosen Notes | | |
| Split the Chosen Notes at the Cursor | | |
| Transpose ▸ | | Up 12, 7, 1; Down 1, 7, 12. |
| Double an Octave Up / Down | | A copy of each chosen note an octave away. |
| Remove Duplicate Notes | | Notes played twice together become one. |
| Runs ▸ | | Add a Run…, Turn the Chosen Notes into a Run, Edit the Run…, Make the Run Ordinary Notes. |
| Give the Chosen Notes To… | | The chosen notes copied (or moved) to the tracks ticked, at the same place in the song. |
| Play Chords to Revoice | | The top bar's Play Chords: chords played on a MIDI keyboard replace the chosen clips' chords one after another. |
| Join | ⌘J | The chosen clips on each track into one. |
| Ripple Editing | | Deleting a clip pulls the later clips on its track back. |
| Insert Bars at the Cursor… | | |
| Delete the Loop Range's Bars | | |
| Duplicate the Loop Range | | |
| Add a Section from the Loop Range | | |

### Track

| Item | Key |
| --- | --- |
| Add Track | ⌘T |
| Add Folder | ⇧⌘T |
| Mix Format ▸ (Stereo, Quad, 5.1, 7.1) | |
| Add Return | |
| Add Summing Track | |
| Add Clip Launcher Track | |
| Add FX Track | |
| Add Cue Track | |
| Put the Chosen Tracks in a Folder | |
| Rename the Chosen Tracks… | |
| Duplicate Several Times… | |
| Tidy by Name | |
| Random Names for New Tracks | |
| Predictive MIDI | Tab and ⌥Tab in the piano roll, while it suggests something |
| New Version | |
| Add a Plug-in… | |
| Duplicate | |
| Delete | |
| Arm for Recording Audio / MIDI / Audio and MIDI / MIDI Input | |
| Carry On in the Same Combination | |
| Playable Range… | |
| Library Settings ▸ (and the .nki tests for Kontakt) | |
| Activate Plug-ins | Every plug-in on the chosen tracks switched on (loaded), one undo step |
| Deactivate Plug-ins | Every plug-in on the chosen tracks switched off: unloaded, settings kept |
| Load Instruments Only When Needed | |
| Freeze Tracks When the Computer Is Busy | |
| Articulation Maps ▸ | |

### Transport

| Item | Key |
| --- | --- |
| Play / Stop | Space |
| Record | R |
| Record at Half Speed | |
| Quick Sample Record | |
| Stop and Go to the Start | Home |
| Go to the Start | Return |
| Go to the End | End |
| Loop | L |
| Punch In and Out | |
| Set the Punch Range to the Loop | |
| Metronome | |
| Count-in | |
| Metronome Clicks ▸ (Beats, Beats in 2, 3, 4) | |
| Capture MIDI | ⇧⌘R |
| Capture Audio (the Last 30 Seconds) | |
| Tap Tempo | |
| Ramp the Tempo to Here | |

### Automation

| Item | Key |
| --- | --- |
| Automate (the last touched control) | |
| Modulate (the last touched control) ▸ | |
| MIDI Learn (the last touched control)… | ⌘L |
| MIDI Mappings ▸ | |
| Mode: Off, Read, Touch, Latch, Write, Trim | |

### View

| Item | Key |
| --- | --- |
| Devices | D |
| Editor | E |
| Mixer | X |
| Meters | Y |
| Browser | ⌘B |
| Lower Zone | |
| Section Lane | |
| Chord Lane | |
| Tempo Lane | |
| Note Colours ▸ (By Track, By Velocity, By Pitch) | |
| Chord Tones on Notes | |
| Taller Chosen Track | |
| Shade the Scale in the Piano Roll | |
| Follow Playback | |
| Zoom to Fit | F |
| Workspaces ▸ | |
| Text Size ▸ (50% to 200%) | ⌘0 for 100%, ⌘= bigger, ⌘- smaller |
| Theme Manager… | |

### Scripts

Your scripts, then **Show the Scripts Folder** and **Add the Example
Scripts**.

### Help

| Item | Does |
| --- | --- |
| Keys… | The Keys window: every command and its key. |
| Show Crash Reports | The folder of crash reports. |
| Kalibre on GitHub | |

---

## 20. Every Key Command

These are the keys Kalibre starts with. Change any of them in **Help > Keys…**
(a window of its own; ⌘W or Esc closes it):
click a command, then press its new key. Esc leaves it as it was; Delete takes
its key away; **Default Key** puts one back, **All Defaults** puts them all
back. A key does one thing: giving it to a command takes it from any other.
The menus always show the key a command has now.

![The Keys window](guide/keys.png)

*The pictures in this guide are drawn on Linux, so this list says Ctrl+ where
the Mac says ⌘.*

### Playing

| Key | Command |
| --- | --- |
| Space | Play or Stop |
| Return | Go to the Start |
| Home | Stop and Go to the Start |
| End | Go to the End (where the last clip ends) |
| R | Record |
| L | Loop |
| ⇧⌘R | Capture MIDI |

### Editing

| Key | Command |
| --- | --- |
| ⌘Z | Undo |
| ⇧⌘Z | Redo |
| ⌫ | Delete |
| Delete (forward) | Delete |
| ⌘D | Duplicate |
| ⌘E | Split at the Cursor |
| ⌘J | Join the Chosen Clips |
| ⌘A | Choose Every Note |
| Q | Quantise |
| ⇧Q | Context Quantise |
| Esc | Let Go of the Choice |

### Tracks

| Key | Command |
| --- | --- |
| ⌘T | Add Track |
| ⇧⌘T | Add Folder |
| M | Mute the Chosen Tracks |
| S | Solo the Chosen Tracks |
| ⌘L | MIDI Learn (the last touched control) |

### Views

| Key | Command |
| --- | --- |
| D | Devices |
| E | Editor |
| X | Mixer |
| Y | Meters |
| ⌘B | Show or Hide the Browser |
| (none) | Show or Hide the Lower Zone |
| F | Zoom to Fit |
| ⌘= | Bigger Text |
| ⌘- | Smaller Text |
| ⌘0 | Text at 100% |

### Files

| Key | Command |
| --- | --- |
| ⌘N | New |
| ⌘O | Open |
| ⌘S | Save |
| ⇧⌘S | Save As |
| ⌘I | Import Audio or MIDI |
| ⇧⌘E | Export the Mix |
| ⌘, | Audio and MIDI Settings |
| ⌘Q | Quit |

### Tools

| Key | Tool |
| --- | --- |
| 1 | Select |
| 2 | Range |
| 3 | Split |
| 4 | Glue |
| 5 | Erase |
| 6 | Zoom |
| 7 | Mute |
| 8 | Draw |
| 9 | Line |
| (none) | Play, Hand, Drumstick, Time Warp, Run: give them keys in Help > Keys. |

### Keys that work in one place

These aren't in the Keys list: they belong to where you are.

| Where | Key | Does |
| --- | --- | --- |
| Piano roll | ↑ / ↓ | Chosen notes up or down a semitone |
| Piano roll | ⇧↑ / ⇧↓ | Up or down an octave |
| Piano roll | ← / → | Earlier or later by a grid step |
| Piano roll | ⇧← / ⇧→ | Earlier or later by a bar |
| Piano roll | Esc | Let go of the notes; again, leave the piano roll |
| Piano roll, with Predictive MIDI's darker notes shown | Tab | Keep them |
| | ⌥Tab, or ⇧Tab | Another idea |
| | Esc | Let them go |
| Step input on | 1 to 8 | Write the held notes: 1/128, 1/64, 1/32, 1/16, 1/8, 1/4, 1/2, 1/1 |
| Step input on | 9 / 0 | Dotted / triplet |
| Step input on | - | A rest |
| The toolbox | Esc | Close it |
| The Sounds tab | ↑ / ↓ | The sound above or below, heard |
| The Sounds tab | ← / → | Shut or open a folder |
| The Sounds tab | Return | Put the sound on the chosen track at the cursor |
| Questions Kalibre asks | Return / Esc | The default button / Cancel. A question with a name or number to type has it chosen, ready: just type. |
| Keys window | Esc / Delete | Leave the key / take it away |

---

## 21. Every Mouse Gesture

### Anywhere

| Gesture | Does |
| --- | --- |
| ⌃ Control-right-click (arrangement, piano roll) | The toolbox. |
| Control-click alone | The Mac's right-click, as always. |
| Hover | The message line says what's under the pointer; tooltips say what a control does. |

### The ruler and the lanes under it

| Gesture | Does |
| --- | --- |
| Click the upper half of the ruler | Move the cursor. |
| Drag along the lower half (or Shift-drag) | Draw the loop range. |
| Double-click the ruler | Add a marker. |
| Right-click the Sections lane | Add a section. |
| Right-click a section | Its menu. |
| Shift-drag a section | Move it, and everything in it, to another bar. |
| Drag a tempo point | Change it. **⌥ Option**-drag: ramp to it. |

### Track headers

| Gesture | Does |
| --- | --- |
| Click | Choose the track. Shift, Option, Command as everywhere. |
| Double-click the name | Rename. |
| Right-click | The track menu. |
| Drag onto a folder | Put it in the folder. |
| Drag the headers' right edge | Make them wider or narrower. Double-click it for the standard width. |
| ⌥ Option-click a button | Add the track to the choice instead. |
| Arm: click / right-click / Shift-click / Shift-right-click | Audio / MIDI / both / MIDI input. |
| Click **L** | Keep the track loaded (lit), or let it be unloaded and frozen as needed again. |
| Right-click under the tracks | Add a track. |

### Clips

| Gesture | Does |
| --- | --- |
| Double-click an empty lane | A new one-bar MIDI clip (on an FX track, a clip that switches its effects on). |
| Click | Choose. |
| Drag | Move. **⌥** copies; **⌘** off the grid. |
| Drag an edge | Trim. |
| Drag a top corner handle (audio, FX clips) | Fade in or out; on an FX clip, its effects. |
| Drag a warp marker | Move that moment of the audio. |
| Right-click | The clip menu. |
| Drag across a take's lane | Use that take there. |
| Drop files (from the Finder or the Sounds tab) | Import them there. |

### Scrolling and zooming

| Gesture | Does |
| --- | --- |
| Scroll | Up and down the tracks. |
| Shift-scroll, or sideways | Along the song. |
| ⌘-scroll, or pinch | Zoom around the pointer. |
| Two-finger swipe over the device rack | Along the rack. |
| Drag the browser's right edge | Make it wider or narrower; past its narrowest, it shuts. |
| Drag (or click) the bar at the window's left edge | Open the browser again. |
| Drag the lower zone's top edge down | Make it shorter; past its shortest, it shuts. |
| Drag (or click) the bar along the bottom | Open the lower zone again. |

### Editors

The piano roll, drums, steps, Euclidean and notation have their own tables in
[Section 7](#7-writing-notes-the-editors). With the piano roll's **Run** tool:
drag for a run, drag a run's ends or line to change it, click its line for its
settings ([Runs](#runs)). With Select, a chosen run's ends drag too.

### Knobs and faders

| Gesture | Does |
| --- | --- |
| Drag | Change it. |
| Double-click pan | Back to the centre. |
| Moving one by hand | It becomes the last touched control ([Section 12](#12-automation-and-modulation)). |

---

## 22. When Something Goes Wrong

- **A plug-in crashed while scanning.** It's turned off, with the reason, in
  the Plug-in Manager (**Only Turned Off**). After updating it, choose it and
  click **Scan Again**.
- **A device goes quiet and the message line says it was silenced.** It sent out
  something that isn't sound, which would have silenced the whole song, or
  something dangerously loud. The rest plays on; click **Load Again** to start
  that device afresh.
- **The message line says a device produced a dangerously loud burst.** Some
  plug-ins, SINE Player among them, can send one as they start. Kalibre
  silences it before it's heard, and in exports, and starts the device afresh;
  there's nothing to do. Sound has to be 60 dB over full scale to be stopped,
  so one that's only too loud isn't: turn it down.
- **Kalibre crashed.** A crash report is written, naming the plug-in that was
  playing; you're told on the next start. **Help > Show Crash Reports**.
  Some plug-ins (often copy-protected ones) put their own crash handling in
  Kalibre's place, so Kalibre can't write its report; then, on the next
  start, Kalibre brings in the Mac's own report of the crash instead, into
  the same folder. If Kalibre was taking a plug-in's picture when it
  happened, the message says which, and **Take Pictures** leaves that one
  out from then on.
  On the next start, **Restore** brings back the newest autosave. **File > Open
  an Autosave** and **Open a Backup** have the earlier ones.
- **Files are missing.** File > **Relink Missing Files…** and choose the
  folder they're in.
- **Something's too quiet or loud on export.** File > Export… and one of
  the loudness buttons (For Streaming, For Apple Music, For Broadcast).
- **It sounds different with Use Every Core.** It shouldn't: switch it off in
  the Audio tab, and say which plug-in.
- **The arrangement, the piano roll or the meters draw wrongly** (a
  flicker, a smear, something in the wrong place). When there's a lot to
  draw, the graphics card draws them. To see them drawn the old way, quit
  Kalibre and open it from Terminal with
  `KALIBRE_SOFTWARE_DRAWING=on open -a Kalibre` (on Windows, in a Command
  Prompt: `set KALIBRE_SOFTWARE_DRAWING=on` then start Kalibre from it; on
  Linux, `KALIBRE_SOFTWARE_DRAWING=on` before its command). If that fixes
  it, say what you saw.
- **To try the Mac's own menus** (they'll replace Kalibre's drawn ones once
  you're happy with them): quit Kalibre and open it from Terminal with
  `KALIBRE_OWN_MENUS=on open -a Kalibre`. Every right-click menu and the
  menu bar are then the Mac's own, and the menu bar shows each command's
  key beside it. If anything is missing or wrong, say what.
- **Undo.** Every gesture is one step: ⌘Z, or **Undo** beside the message.

---

## 23. A Secret

**Click the Making Music timer in the top bar seven times in a row** (left
clicks, each within a second and a half of the last). **DAW Battle Pass**
opens, in a window of its own: the whole of it, as it was in REAPER, with its
eight pages (Pass, Quests, Shop, Gear, Loot, Ideas, Trophies, Stats), its
celebrations, crates, gear, ideas and achievements.

![DAW Battle Pass's welcome](guide/battle-pass-welcome.png)
![The Pass page](guide/battle-pass-pass.png)

- **It's always running**, from a few seconds after Kalibre opens until it
  quits, whether its window is open or not: every 15 minutes of music-making
  unlocks a tier, every hour a big one, and its rewards wait for you. Close
  its window with its close button or ⌘W; **Esc** skips a celebration.
- **What counts** is what Kalibre sees: edits, playing and recording, the
  cursor, the mouse and keys while Kalibre is the app in front. New tracks,
  clips, notes, plug-ins, recorded takes, markers and sections earn XP.
- **An idea you win** goes into the song at the cursor, on the chosen track
  (a new one if none is), as one undo step (**Insert MIDI**, in the Ideas page); an arrangement
  becomes sections (**Add Sections**); a tempo becomes the song's.
- **Your progress** is kept in Kalibre's folder
  (`~/Library/Application Support/Kalibre/Data/DAW Battle Pass/`). The first
  time, the progress your REAPER copy saved is brought over, if there is one.
  Three backups are kept beside it, and used if the save is damaged. If it
  can't be saved, a full disk say, the window says so, and the Stats page why.
- It looks like the rest of Kalibre (rounded buttons and boxes) and speaks
  Kalibre's language: songs, clips, sections, plug-ins. There's
  no "start with REAPER" setting: it always runs with Kalibre. Its quests ask
  for the same things as in REAPER (clips where REAPER said media items,
  sections where it said regions), and its rules are the same.

![Quests](guide/battle-pass-quests.png)
![The Shop](guide/battle-pass-shop.png)
![Loot](guide/battle-pass-loot.png)
![Stats](guide/battle-pass-stats.png)

---

*This guide describes Kalibre as it is. What's built and what isn't is in
[FEATURES.md](FEATURES.md); why it works as it does is in
[decisions](decisions/README.md).*
