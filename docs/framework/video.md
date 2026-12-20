# A film in a view (`kf::ui::Video`)

**In one sentence:** the picture in the lower zone's Video tab, a film the
system plays (the Mac's AVFoundation, Windows' Media Foundation), kept in step with Kalibre's playhead,
in place of JUCE's `VideoComponent`.

**Status:** done on the Mac (0199, layer 6) and on Windows (layer 7,
piece 6, step 6: checked by CI's Windows, no Windows machine here), no
JUCE, each proved against JUCE's `VideoComponent`; Linux has none, as JUCE
has none.
**Code:** `Source/Framework/Video.h`, `VideoMac.mm`, `VideoWin.cpp`, `VideoNone.cpp`;
`Source/App/VideoView.*` (the tab); the tests' JUCE windows placed it
through `JuceView::HostedPlacer` until 0199 layer 7, piece 9 deleted them · **Tests:** the two
"stage 6 (0199, layer 6): …film…" tests in `Tests/App/TestOwnLeftovers.cpp`
(the test film made by `Tests/App/TestOwnLeftoversMac.mm`) · **Decision:**
0199 (the Video tab, 0046)

## What it does

File > Import Video puts a film on the timeline and its sound on a track of
its own (0046). The Video tab shows its picture: playing while the song
plays, jumping when it locates, and showing the frame at the cursor when
stopped, its start where the film was put (its offset); before its start its
first frame, after its end its last. Its own sound is silent: the track plays
it, so it can be mixed.

`kf::ui::Video` is a view the system draws (a `kf::ui::NativeChild`): on
the Mac an `AVPlayer` whose picture is an `AVPlayerLayer`, the view's own
layer, made as JUCE's `VideoComponent` made it (its layer, not AVKit's
controls). The same calls and answers as JUCE's: opened from a file (any
file the system is given a path to opens, as with JUCE: one it can't play
shows nothing and has no length), played, stopped, sought to the frame (no
tolerance either side, in hundred-thousandths of a second, as JUCE's), its
place, its length and size once the system has read them, its volume, and at
its end stopped and put back at the start.

It replaced JUCE's `VideoComponent` (`juce_video` was linked only by the
tests, for their comparison, until JUCE went in 0199 layer 7, piece 9).

## How to use it

```cpp
kf::ui::Video film;
add (film);                                   // a child view, placed as any is
if (auto r = film.load (file); r.failed()) say (r.getErrorMessage());
film.setVolume (0.0f);                        // its sound is a track's
film.setPosition (12.5);                      // to the frame
film.play();  /* ... */  film.stop();
const double length = film.getDuration();     // 0 until the system has read it
```

`colourShown()` gives the colour at the middle of the picture the player has
decoded now (for tests: the frame shown changes as it's sought).

## Threads

The message thread only, as JUCE's. Not for the audio thread.

## Each system

| | The Mac | Windows | Linux |
| --- | --- | --- | --- |
| The film | AVFoundation: `AVPlayer`, `AVPlayerLayer` in an `NSView` of Kalibre's own | Media Foundation: `IMFMediaEngine` serving frames, drawn into a child window of Kalibre's own | none (JUCE has none): the tab says only its sound plays |

On Windows Media Foundation's media engine (`IMFMediaEngine`) serves the
frames (its frame-server mode: no Direct3D); each new one, seen 60 times a
second, is copied out through WIC and drawn into the `NativeChild`'s own
window, stretched to it (the tab gives it the film's shape). As JUCE's
DirectShow one: `load` waits for the film to open (up to 10 seconds), so its
length and size are known when it returns, and a file that can't be opened
fails then. `mfplat.dll` is opened when the first film is, not linked:
where it's missing (a Windows Server without Media Foundation) `available()`
is false and nothing is shown.

## Switches and settings

None: it's Kalibre's own. (JUCE's windows, `KALIBRE_JUCE_WINDOWS=on`, held
it too, placed in their own native view, until 0199 layer 7, piece 6.)

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| The Video tab is empty though a film was imported | The system can't play the file (its codec): it opens, as with JUCE, but has no length | Convert the film to H.264 or HEVC in a `.mov` or `.mp4` |
| The picture is a frame behind or ahead of the sound | The tab follows the playhead 30 times a second and corrects only past 80 ms while playing (as before) | Expected; stopped, it's to the frame |

It writes nothing to the log; "The video couldn't be opened." in the
message line when the file has no path.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/leftovers/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Opened; its length and size; volume | "stage 6 (0199, layer 6): a film on the Mac and Windows, as JUCE's: length, size, seeks, play, its end" (a 3 s test film the test makes) | passes | passes: the same length, size, volume |
| Sought: its place afterwards, to the frame | the same test (5 places) | passes | passes: within a millisecond of JUCE's |
| The picture shown changes with the place | the same test (red, green, blue) | — (JUCE's gives no frames) | passes |
| Played and stopped; its end (stopped, back at the start) | the same test | passes | passes |
| A file that isn't there | the same test | opens, no length | the same |
| The tab: the film's own shape, as big as fits, silent, the frame at the cursor less its offset, its first before, its last after | "…the Video tab's film: its shape, silent, at the cursor less its offset" | passes (before) | passes |
| Following the playhead while the song plays | by hand: import a film, play | passes | passes: tried in the UAT of 16 December (T8: a test film's clock in step while playing and after a jump; the offset not tried) |
| Windows: the same two tests, its film a plain AVI (`Tests/App/TestOwnLeftoversWin.cpp`) | CI's Windows | DirectShow | Media Foundation: run on CI's Windows since Build 902 (19 December) |

From piece 8 of layer 7 (20 December), JUCE's VideoComponent played
beside Kalibre's only while JUCE was here, and what it answered (loaded,
length and size, stopped, at its end, closed, a missing file) is kept a
file per system (`Tests/App/References/leftovers/film-mac.txt`, and
`film-windows.txt` from the recording run, piece 9).

## Measures

None.

## History

- 18 December 2026 (0199 layer 7, piece 6, step 6): Windows' own, Media
  Foundation's media engine, in place of JUCE's DirectShow; `juce_video`
  out of the app; the two tests on Windows too, with an AVI the test writes.

- 15 December 2026 (0199, layer 6, piece 6): the Mac's own (AVFoundation),
  proved against JUCE's `VideoComponent`; the tab uses it on the Mac,
  JUCE's still on Windows.
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, per system.
