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
