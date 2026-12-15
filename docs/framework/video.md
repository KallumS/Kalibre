# A film in a view (`kf::ui::Video`)

**In one sentence:** the picture in the lower zone's Video tab, a film the
system plays (the Mac's AVFoundation), kept in step with Kalibre's playhead,
in place of JUCE's `VideoComponent`.

**Status:** half-way (0199, layer 6, its sixth piece): Kalibre's own on the
Mac, no JUCE, proved against JUCE's `VideoComponent`; Windows still JUCE's
`VideoComponent` (below, what's left); Linux has none, as JUCE has none.
**Code:** `Source/Framework/Video.h`, `VideoMac.mm`, `VideoNone.cpp`;
`Source/App/VideoView.*` (the tab); JUCE's windows place it through
`JuceView::HostedPlacer` (`Source/App/UiJuce.cpp`) · **Tests:** the two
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

It replaced JUCE's `VideoComponent` on the Mac (`juce_video` is still linked
there for the tests' comparison and on Windows for the tab).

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
| The film | AVFoundation: `AVPlayer`, `AVPlayerLayer` in an `NSView` of Kalibre's own | JUCE's `VideoComponent` still: DirectShow, with Media Foundation's Enhanced Video Renderer (or VMR-7) | none (JUCE has none): the tab says only its sound plays |

What Windows needs to be Kalibre's own (not done): JUCE's
`juce_Video_windows.h` ported, about 700 lines: a DirectShow filter graph
(`CLSID_FilterGraph`, `RenderFile`), the EVR renderer (`CLSID_EnhancedVideoRenderer`,
`IMFVideoDisplayControl`, its video window a child `HWND` of Kalibre's own,
in a `kf::ui::NativeChild`) with VMR-7 when EVR is missing, `IMediaControl`,
`IMediaPosition` and `IBasicAudio` for play, stop, place, length and volume,
the graph's events (`IMediaEventEx`, to a window message) for its end, and
`IBasicVideo` for its size; then the same two tests on Windows (CI). It can't
be tried here: no Windows machine, and the stand-in headers don't have
DirectShow's.

## Switches and settings

None: on the Mac it's Kalibre's own. JUCE's windows
(`KALIBRE_JUCE_WINDOWS=on`) hold it too, placed in their own native view.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| The Video tab is empty though a film was imported | The system can't play the file (its codec): it opens, as with JUCE, but has no length | Convert the film to H.264 or HEVC in a `.mov` or `.mp4` |
| The picture is a frame behind or ahead of the sound | The tab follows the playhead 30 times a second and corrects only past 80 ms while playing (as before) | Expected; stopped, it's to the frame |

It writes nothing to the log; "The video couldn't be opened." in the
message line when the file has no path.

## Parity with JUCE

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Opened; its length and size; volume | "stage 6 (0199, layer 6): a film on the Mac, as JUCE's: length, size, seeks, play, its end" (a 3 s test film the test makes) | passes | passes: the same length, size, volume |
| Sought: its place afterwards, to the frame | the same test (5 places) | passes | passes: within a millisecond of JUCE's |
| The picture shown changes with the place | the same test (red, green, blue) | — (JUCE's gives no frames) | passes |
| Played and stopped; its end (stopped, back at the start) | the same test | passes | passes |
| A file that isn't there | the same test | opens, no length | the same |
| The tab: the film's own shape, as big as fits, silent, the frame at the cursor less its offset, its first before, its last after | "…the Video tab's film: its shape, silent, at the cursor less its offset" | passes (before) | passes |
| Following the playhead while the song plays | by hand: import a film, play | passes | not yet tried by hand (the same code as JUCE's, on the same calls) |
| Windows | — | DirectShow | not yet: JUCE's still |

## Measures

None.

## History

- 15 December 2026 (0199, layer 6, piece 6): the Mac's own (AVFoundation),
  proved against JUCE's `VideoComponent`; the tab uses it on the Mac,
  JUCE's still on Windows.
