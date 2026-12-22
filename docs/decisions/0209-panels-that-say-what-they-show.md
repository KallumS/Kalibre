# 0209. Panels that say what they show

22 December 2026. The musician: "Shift to the declarative approach" (their order
after JUCE, 21 December), "Stick with the declarative plan" when a WebView was
talked over. Staying in C++.

## Decision

- **`kf::ui::Declared`** (docs/framework/declared.md): a panel says everything it
  holds, as things are now, in one function; the framework compares that with
  what's on screen, and makes, keeps, tells, places or takes away only what
  differs. After any control is used, the panel's brought up to date by itself.
- **On the controls and windows there are**: the same buttons, lists and boxes,
  drawn by the same theme. Nothing looks or works another way because of it.
- **A panel at a time**, each looked at before and after: the same picture to the pixel.
  First the settings windows (Studio, Keys, Library Folders, the Plug-in Manager, the
  Articulation Manager), then the panels made of controls.
- **What's drawn by hand stays so**: the arrangement, the piano roll and the like are
  one picture of many things, not controls; asking for every note each time would
  only cost. They're held in a panel as they are.
- **A control taken away calls nothing more**, so what's typed for one thing is never
  given to the next one chosen.

## Found on the way

- A send's knob in the mixer let go after the first small move of a drag: the strip made its send
  knobs again at every change, the one in the hand too. They're kept now. Failed first.
- A modulator's knobs stayed where they'd been dragged after Undo (the sound went back, the knob
  didn't). Failed first.
- Match's tip went on saying what it was adding after it was switched off.
- A tip's words are wrapped once and kept, not for every button that has them: a mixer of a
  thousand tracks opens in 0.20 s, from 0.35 (debug).
- The Sounds tab's words for someone who's chosen no folders yet ("Choose the folders with
  your samples…") were drawn behind its list, so never seen. They show now, over its button.
- The Studio window forgot a port that's not plugged in just now (a clock's, a
  control surface's) as soon as anything else in it was changed: it read all its lists
  back at once. Each control now changes its own setting and no other, and a port that's
  away is shown as **Not Plugged In** in its list.
- A screen reader hears the settings windows' words (headings, labels, what's found);
  they were only drawn.

## Proved by

`Tests/Framework/TestDeclared.cpp` (laid out, kept, told, moved, let go of, asked again
while it's being asked, how long it takes); `Tests/App/TestDeclared.cpp` (the Studio's
settings, the port that's away, which failed first, both managers used, every
control in its window and none over another). The windows' pictures from before and after,
20 of them (two themes, two text sizes, twice the pixels), are the same file for file on the Mac.
The browser's, 120 (five pages, three widths, two heights, two themes, two text sizes): the
same but for those words, and the Sounds tab's status line a point higher in a browser too short for it.
The mixer's, 16 (two heights, two themes, two text sizes, stereo and surround): the same, all of them;
its buttons, and its knobs dragged slowly, each one undo step.
The device rack's, 8 (four kinds of modulator, a device on, one off, one not installed, the Note
Splitter; two heights, two themes, two text sizes): the same, all of them.

## Left as they are

- The arrangement, the piano roll, the notation, the pattern grids, the Sample Editor and the meters: drawn by hand (above).
- The top bar, the transport and the lower zone's bars: a few fixed controls that never come or go
  but by choice, with their own rules for what fits; nothing to gain yet.
- The Audio tab: its tests need a sound card's lists, so they're CI's; to do only with those.
