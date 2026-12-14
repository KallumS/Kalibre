# 0197. The window, the rest (stage 5b): Kalibre's own views, menus, controls, text and windows, a layer at a time

## Context

Stage 5a (0196) is done: the heavy views draw on the graphics card on all
three systems, each frame wherever it's the quicker. The rest of the window
is still JUCE's: the views themselves (`Component`), their mouse and keys,
menus, questions, controls, text boxes, file panels and windows. Counted on
13 December, in `Source/App` and `Source/Engine`:

| JUCE's | Uses | | JUCE's | Uses |
| --- | --- | --- | --- | --- |
| `KeyPress` | 275 | | `Path` | 58 |
| `MouseEvent` | 210 | | `AlertWindow` | 44 |
| `PopupMenu` | 209 | | `DocumentWindow` | 42 |
| `Graphics` | 188 | | `Font` | 37 |
| `Component` | 172 (52 files) | | `LookAndFeel` | 35 |
| `FileChooser` | 81 | | `Desktop` | 25 |
| `Image` | 77 | | `ListBox`, `TextButton`, `Label`, `ToggleButton` | 22, 21, 21, 20 |
| `Slider` | 75 | | `TextEditor`, `ComboBox`, `GlyphArrangement` | 16, 15, 14 |

The plan (`docs/research/OWN-FRAMEWORK.md`) calls 5b larger than every
stage before it together, with the most risk: text input in every
language, screen readers, high-DPI screens, menus and file panels that look
native. And the musician's aims stand: nothing lost or worse than JUCE's, a
window that answers within a frame, rock-solid.

## Decision

5b in seven layers, in order, each built, tested and documented before the
next, every build a Kalibre to use, JUCE's way behind a switch until each
part's parity list is green on all three systems:

1. **Measured, and counted.** `tools/juce_uses.py --ui` counts JUCE's
   window side, folder by folder and file by file: the number that goes
   down. KalibreBench's `ui.*`: the time to open a menu, a question, a
   settings window, and to type a character into a text box, beside
   `response.*` and `screen.*`. And a screen reader's view, counted: every
   control the app tests can reach, its role and the name a screen reader
   says (JUCE's accessibility tree), so Kalibre's own can be held to at
   least as many named.
2. **`kf::ui`: one way to be a view.** A view, its children, bounds, mouse
   and keys in Kalibre's own types (`kf::ui::Mouse`, `kf::ui::Key` in place
   of `MouseEvent` and `KeyPress`), focus, and its role and name for screen
   readers, drawn with `kf::draw` (0196). First carried by a JUCE
   `Component` (`JuceView`), so the views move onto it a file at a time and
   nothing changes; proved by the app tests and KalibreRender's pictures,
   byte for byte.
3. **Menus and questions.** `kf::ui::Menu` in place of `PopupMenu`, shown
   by each system's own menus (AppKit's `NSMenu`, Win32's popup menus, and
   on Linux Kalibre's own, drawn with `kf::draw`), the menu bar too; the
   questions (`AlertWindow`) as `kf::ui` views inside the main window, as
   0002 has them; file panels each system's own (the Mac's already are:
   `FilePanelsMac.mm`; Windows' `IFileDialog`; Linux's through the desktop
   portal, else Kalibre's own).
4. **Controls.** Buttons, toggles, sliders, lists, combo boxes, labels,
   scroll views and tooltips of Kalibre's own, drawn with `kf::draw` (on
   the card when it's quicker), keyboard and screen readers from the start.
   Proved against JUCE's: pictures, every key, every mouse rule, and the
   screen reader's view from layer 1.
5. **Text.** `kf::ui::TextBox`: typing in every language through each
   system's own input (macOS's `NSTextInputClient`, Windows' TSF, IBus and
   XIM on Linux), selection, undo, copy and paste, right to left; text laid
   out and drawn by each system's own (Core Text, DirectWrite, HarfBuzz and
   FreeType, as JUCE does on Linux). The hardest layer: proved against
   JUCE's `TextEditor` key by key, and by hand in the languages the
   musician uses.
6. **Windows.** `kf::ui::Window` of each system's own (an `NSWindow` whose
   view draws straight into a Metal layer, so the card's pictures needn't
   be copied back as in 5a; a Win32 window with a DXGI swap chain; X11 and
   Wayland with EGL), with high-DPI screens, drag and drop, full screen,
   and the screen readers' own bridges (NSAccessibility, UI Automation,
   AT-SPI). Plug-ins' windows stay in their helpers (0192).
7. **Switched over**, a window at a time: the settings windows first, then
   the browser, then the main window; JUCE's behind
   `KALIBRE_JUCE_WINDOWS=on` for a few builds, then stage 6.

What isn't changed in 5b: what's on screen, where, its colours (0132), its
words (Apple's guidelines), the piano roll's mouse rules (0009), one window
for the music (0002). Only what makes it.

## Consequences

- Each layer can be stopped after: the views on `kf::ui` (2) are worth
  having even on JUCE's windows, as `kf::draw` was.
- Kalibre's own text input and screen-reader bridges are where JUCE's
  years of fixes are hardest to match; layer 5 and 6's parity lists are the
  longest, and nothing switches until they're green.
- Linux and Windows are tried on CI only, unless the musician has them;
  the Mac's are tried by hand from each build's "To try" list.

## Progress

- Layer 1 (13 December): counted and measured. `tools/juce_uses.py --ui`:
  2,024 uses of JUCE's window side in 115 files (views 1,348, menus and
  questions 342, controls 258, text 16, windows 60). `KalibreBench --ui` on
  the musician's Mac: a menu 10.6 ms from asked for to drawn, a question
  13.6 ms, a settings window 17.3 ms, a typed character 0.08 ms. App test
  "ui (0197, layer 1)": a screen reader finds 100 elements in the demo
  song's window (the browser on its Plug-ins tab, the lower zone on Devices,
  set by the test so earlier tests' settings can't change it), 74 of them
  controls, and can say a name for 72 (not the arrangement's two scroll bars); Kalibre's own is held to as many and no
  more unnamed.
- Layer 2 (13 December), begun: `kf::ui` (`Source/Framework/Ui.*`, no JUCE):
  `Key` (JUCE's text for a key, written and read as JUCE's `KeyPress` does,
  2,324 keys proved the same; Kalibre's own codes, the same on every system),
  `Modifiers`, `Mouse`, `Wheel`, `Role`, `View` and `Peer`; the bridge
  (`Source/App/UiJuce.*`): `JuceView`, a JUCE Component carrying a view, its
  children each in one of their own, with the screen reader's role, title,
  help and press; `Carried<V>` for a JUCE parent holding a view by value.
  Views keep JUCE's names where they mean what JUCE's do (`getWidth`,
  `setSize`, `repaint`), so their code moves with few changes. First moved:
  `Keys` (Help > Keys..., `Keys.json` through kf::json, byte for byte as
  JUCE wrote it) and the Meters tab (`MetersView`, a `kf::ui::View` with a
  `kf::Timer`, pixel for pixel as before). `tools/juce_uses.py --ui` now
  keeps the bridges (`UiJuce`, `DrawJuce`) apart: 1,967 uses to move before,
  1,935 after. The screen-reader test now sets the window the same each time
  (the browser on Plug-ins, the lower zone on Devices): run after other
  tests, it had counted what their settings left shown.
- Layer 2, the notation editor (13 December): `NotationView` a `kf::ui::View`;
  its note-value buttons and CC lanes, still JUCE's until layer 4, inside it
  as `uikf::Foreign`. KalibreRender's three notation pictures and the Meters
  tab's are pixel for pixel as before. JUCE's window side to move: 1,932.
- Layer 2, the piano roll (13 December): `PianoRoll` and its `CcLanes`, the
  Keys panel, `VideoView` and `OfflineFxView` are Kalibre's views. The piano
  roll's mouse code reads Kalibre's mouse through `uikf::Event` (JUCE's
  names over it), so its rules (0009) are as they were, proved by the tools'
  and piano roll's tests; its playhead follows the screen through
  `View::onEachFrame`, its pointers (the tools' pictures included) through
  `kf::ui::Cursor`. JUCE controls inside a view go in by `uikf::JuceChildren`.
  Words can be italic in `kf::draw` (the CC lanes' marks). JUCE's window
  side to move: 1,859. The musician's word (13 December): the window needn't
  match JUCE's pixel for pixel; edges smoothed differently are fine.
- Layer 2, the sample editor and Library Folders (13 December): both
  Kalibre's views. `kf::draw` draws pictures (`Picture`, `drawPicture`):
  the sample editor's spectrum, and the icons and waveforms of the views to
  come. The card draws a picture as it draws text, a copy at the size drawn
  made once and kept, so no renderer changed. The sample editor had no test;
  its first found Spectrum chosen before a clip made no picture until the
  button was pressed again. `PluginClip` stays JUCE's until layer 6: it holds
  the plug-ins' own windows. JUCE's window side to move: 1,858.
- Layer 2, the Studio window and the Articulation Manager (13 December):
  Kalibre's views, their controls JUCE's inside them; `View::isShowing`.
  KalibreRender's pictures of both are byte for byte as before. JUCE's
  window side to move: 1,852.
- Layer 2, the mixer (13 December): `Mixer`, its `ChannelStrip`s and the
  `LoudnessPanel` are Kalibre's views. The strips that scroll stay in JUCE's
  viewport, each carried (`uikf::Carried`), until Kalibre has a scrolling
  view of its own (layer 4); the master's and the Cue's sit beside it. A
  view has a tooltip (`View::setTooltip`). The mixer's pictures are byte for
  byte as before. JUCE's window side to move: 1,842.
- Layer 2, the pattern editors (13 December): the drum grid, the step
  sequencer, the Euclidean editor and their swing and gate are Kalibre's
  views; the two that scroll ask the lower zone to size them again
  (`onTaller`) in place of reaching for their JUCE parent. Their tests
  found `uikf::componentOf` never found a carrier (`Peer` was a private
  base, so the cast failed): every menu asked to open beside a moved view
  opened at the pointer. Mended, with a test that failed first. The
  toolbox test now waits for JUCE to let the toolbox go (it went 10 ms
  after the test looked). JUCE's window side to move: 1,814.
- Layer 2, the top bar and the transport bar (13 December): both Kalibre's
  views, the top bar's readouts (position, tempo, time, grid, scale, chord,
  the timer, CPU, delay) too, drawn and dragged as before; the bar asks the
  window to lay out again (`onLayout`) in place of reaching for its JUCE
  parent. The song versions test now puts its hidden buttons back: the
  window kept that choice in the tests' settings, and the screen reader
  test after it found two buttons fewer. JUCE's window side to move: 1,778.
- Layer 2, the lower zone, the rack's modulators, the browser and its
  Sounds tab (13 December): Kalibre's views, holding their Kalibre children
  directly; a heavy view now says itself that it's drawn on the graphics
  card (`View::setDrawnOnCard`), so the piano roll and meters inside the
  lower zone still are. The device rack and its plug-in panels stay JUCE's
  until layer 6, as `PluginClip` does: they hold the plug-ins' own windows
  and take drops, and drag and drop is layer 6's; the browser's lists and
  the tool box (a window of its own) wait for layers 4 and 6. Tests that
  looked for the browser among the window's JUCE children ask the window
  for it. JUCE's window side to move: 1,753.
- Layer 2, the track headers, the Plug-in Manager and the devices' own
  panels (13 December): Kalibre's views, their buttons, knobs and lists
  JUCE's inside them: each track's header, the Plug-in Manager, the Keys
  window's holder, the panels in the Export, Import and Split at Transients
  questions, and inside the devices the Stereo Split's scope, the
  Multiband's spectrum, X/Y Morph's pad, Drum Pads' overview, the built-in
  instruments' knobs, the Container's rows, the parts' columns and a JSFX's
  sliders. A view hears of another theme (`View::themeChanged`), so the
  knobs' names still take its colour. The arrangement itself waits for
  layer 6 with the device rack: files, plug-ins and Kalibre Drums' beats
  are dropped on it and clips dragged out of it, and drag and drop is
  layer 6's; so does the window (`MainComponent`), the drag container.
  The devices' editors stay JUCE's `AudioProcessorEditor`s, the plug-in
  window side, until layer 6; the Studio window's holder and the export
  queue's list scroll, and wait for layer 4's scrolling view. Every
  picture is byte for byte as before but for the clock. JUCE's window
  side to move: 1,693.
- 13 December 2026, layer 3 begun, menus: `kf::ui::Menu` (no JUCE) holds
  what a menu holds by JUCE's rules (no separator first or twice running,
  an empty submenu greyed, separators not counted, an item with only an
  action answering -1), proved item for item against JUCE's `PopupMenu`
  built by the same calls. Every menu in Kalibre is one now: the
  arrangement's, the rack's, the browser's, the piano roll's, the devices',
  the plug-in menus and the menu bar's (built as one and handed to JUCE's
  menu bar until the bar moves). `uikf::show` shows one as JUCE's
  `PopupMenu`, or, with `KALIBRE_OWN_MENUS=on` on the Mac, as the Mac's
  own `NSMenu` (`Source/App/MenusMac.mm`), which reads back item for item
  as the menu. Off by default until the musician has tried it; Windows'
  own and Linux's drawn by Kalibre come with layer 6's window. Lua tools'
  `gfx.showmenu` keeps JUCE's: it waits for its answer, which Kalibre's
  menus never do. Left in layer 3: the questions, the file panels and the
  menu bar itself. JUCE's window side to move: 1,496 (menus and questions
  342 → 145).
- 13 December 2026, layer 3, questions: `kf::ui::Question` (no JUCE) holds
  what a question holds (its words, the fields to fill in: words, lists,
  ticks, a list of ticks that scrolls, lines read through, a block of
  words, a panel of Kalibre's own; its buttons, one on Return, one on
  Escape, any greyed) and gives back what was typed, chosen and ticked.
  Every question in Kalibre is one: `uikf::ask` asks it inside the main
  window, as before (0002), as JUCE's `AlertWindow` built from it, proved
  part for part against the same window built by JUCE's own calls; the
  questions' pictures are byte for byte as before. Kalibre's own window
  draws them in layer 6, when its text boxes and lists (layers 4 and 5)
  are its own. Left in layer 3: the file panels and the menu bar. JUCE's
  window side to move: 1,300 (menus and questions 145 → 106).
- 13 December 2026, layer 3, file panels: `kf::ui::FilePanel` (no JUCE)
  says what's asked (open one or several, a folder or several, save, its
  title, where it starts, the kinds of file) and answers Kalibre's own
  files. Every file panel in Kalibre is one, kept by what asks
  (`uikf::FilePanels`, a member as JUCE's `FileChooser` was, so a panel
  open when its device goes is let go of unanswered). It stays the
  system's own panel, through JUCE's, which already asks each system for
  its own (the Mac's NSOpenPanel, Windows' file dialog, the desktop's on
  Linux): nothing would be better for Kalibre drawing its own. JUCE's
  window side to move: 1,219 (menus and questions 106 → 25: the menu bar,
  Lua's waiting menu, and JUCE's own look for what it still draws).
- 13 December 2026, layer 3, the menu bar: on the Mac, with
  `KALIBRE_OWN_MENUS=on`, the menu bar is the Mac's own, made from
  Kalibre's menus (`MainComponent::menuFor`) each time one opens, so its
  ticks and greyed items are current; it writes Kalibre's keys beside the
  items (JUCE's menu bar wrote none, as Kalibre's keys aren't JUCE's
  command manager's) but leaves the keys to Kalibre, so none runs twice;
  the app menu keeps the Mac's Hide and Quit. Windows' and Linux's menu bars
  stay JUCE's `MenuBarComponent` until layer 6, when Kalibre's own window
  draws its own. Layer 3 is done but for what only layer 6 can take:
  JUCE's menu bar on Windows and Linux, the look JUCE draws its menus and
  questions with, and Lua's `gfx.showmenu`, which waits for its answer.
  JUCE's window side to move: 1,218.
- 13 December 2026, layer 4 begun, buttons: `kf::ui::Button` (no JUCE)
  clicks by JUCE's `Button`'s rules (down and up on it; let go off it,
  none; greyed, none; `triggerClick` a moment later, shown held; toggles
  and radio groups told in JUCE's order), and a screen reader hears it as
  JUCE's (a button, with a tick and "On"/"Off" when it toggles; a radio
  button in a group). How it looks is the app's, through `kf::ui::Look`,
  which Kalibre's theme is: a button is drawn as JUCE's `TextButton` was,
  0 pixels apart. `HouseButton` is one now, so every button in Kalibre is
  Kalibre's own; held to itself as it was on `TextButton`, click for click,
  key for key, in an app test. A JUCE parent holds one by its carrier
  (`button.onScreen()`); a device's on/off settings tie to it through
  `uikf::ButtonAttachment`. Its `onStateChange` hears on and off only:
  JUCE's also heard the pointer come over it, which nothing in Kalibre
  used. The renders are as before but for the clock, the playhead and the
  battle pass's motion, and 2 pixels of one question's corner. JUCE's
  window side to move: 1,182 (the count had never seen `HouseButton`, 222
  uses, `TextButton` underneath).
- 13 December 2026, layer 4, tick boxes: `kf::ui::TickBox`, JUCE's
  `ToggleButton` (a click and Return tick and untick it; a screen reader
  hears a toggle), drawn by the theme as JUCE's was, 0 pixels apart; the
  Studio window's ticks and the Export and Import windows' buttons and
  ticks are Kalibre's own. `theme::JuceNamed` gives Kalibre's controls
  JUCE's names while the code around them is JUCE's. JUCE's window side to
  move: 1,175. What's left of JUCE's tick boxes is the questions' own,
  built as JUCE's `AlertWindow` until layer 6.
- 13 December 2026, layer 4, sliders: `kf::ui::Slider` and
  `kf::ui::ValueRange` follow JUCE's `Slider` and `NormalisableRange` line
  for line for what Kalibre uses (linear and rotary, the boxes left, right,
  above and below, skew, velocity drags, the wheel, the keys, double-click
  and Option-click, typed values); held to JUCE's in an app test across five
  of Kalibre's own sliders, value for value and message for message, and a
  screen reader hears the same. Drawn by the theme: no solid pixel apart,
  the rounded edges' smoothing a little different (the musician's word: it
  needn't match), every render identical. The box typed into stays JUCE's
  `Label` in the bridge (`Peer::startTyping`) until layer 5 makes text
  Kalibre's own. Every slider and knob in Kalibre moved; device settings tie
  to them through `uikf::SliderAttachment`. Found on the way, from layer 2:
  a wheel over one of Kalibre's own views that doesn't use it was lost, not
  passed to what holds it (the Studio window didn't scroll over its
  settings); mended, a test failing first. JUCE's window side to move:
  1,132.
- 13 December 2026, layer 4, combo boxes: `kf::ui::ComboBox` follows JUCE's
  `ComboBox` for what Kalibre uses (items by id, separators and headings,
  items that can't be chosen, words that aren't an item's, its menu, keys,
  wheel, notifications); its list is shown by the window's side
  (`Peer::showMenu`: JUCE's PopupMenu laid out as
  getOptionsForComboBoxPopupMenu, or the Mac's own when
  KALIBRE_OWN_MENUS=on). Held to JUCE's in an app test across the Studio's
  timecode, a MIDI port list and a JSFX list, message for message, menu for
  menu, a screen reader's view the same, and drawn with no pixel apart
  (focused and not). The Studio settings and JSFX devices use it. Kalibre's
  own controls now tell a screen reader of a changed value
  (`Peer::valueSaid`), as JUCE's did. Left: the questions' lists (JUCE's
  AlertWindow, until layer 5).
- 13 December 2026, layer 4, labels: `kf::ui::Label`, JUCE's `Label` for
  its words only (typing into one waits for layer 5, so a track's name
  stays JUCE's); held to JUCE's on every pixel and for a screen reader.
  A correction to the sliders' line above: their pictures were compared
  with Kalibre's showing through JUCE's, which made the edges look
  slightly apart; compared each alone on a solid ground, sliders, combo
  boxes and labels are identical to JUCE's, every pixel.
- 13 December 2026, layer 4, scrolling: `kf::ui::ScrollBar` and
  `kf::ui::Viewport`, JUCE's line for line, held to JUCE's in three shapes
  (tall, wide, both) message for message, on every pixel and for a screen
  reader. The arrangement's two bars, the mixer, the device rack, the
  offline effects, the drum grid and Euclidean editors, the Studio
  settings, the drum machine's rows and JSFX's sliders scroll in them;
  JUCE parts inside (plug-ins' windows, the drum machine's rows) go in
  through `uikf::JuceChildren`. Left: the questions' lists (layer 5).
- 13 December 2026, layer 4, lists: `kf::ui::ListBox`, JUCE's line for
  line, held to JUCE's message for message, on every pixel and for a
  screen reader (its rows as a table). The browser's plug-ins, patches,
  presets and sounds, the library's folders, the keys, the Plug-in
  Manager and the Articulation Manager's two lists use it. A row dragged
  still travels by JUCE's DragAndDropContainer, its words handed over by
  `Peer::startDrag`, until layer 6 makes dragging Kalibre's. The tip that
  shows when the pointer rests (JUCE's TooltipWindow, a window of its own)
  moves with the windows, in layer 6; the tips themselves are Kalibre's
  views' already.
- 13 December 2026: layer 4 done. Every control in Kalibre's window is
  Kalibre's own, each held to JUCE's by a side-by-side test (messages,
  pixels, a screen reader). `tools/juce_uses.py --ui` still counts 165
  "controls" in 6 files: the theme's JUCE look and its JUCE-named wrappers
  (`Theme.*`), which draw and name what's still JUCE's: a track's name
  typed into and the questions' boxes (layer 5), the tip window and the
  look itself (layer 6). They go with those layers.
- 13 December 2026, layer 5: `kf::ui::TextBox`, JUCE's `TextEditor` for
  one line, line for line: its keys (`TextEditorKeyMapper`), its mouse,
  its undo steps (a new one after a moved caret or a fifth of a second's
  pause), its restrictions, its menu, its border and indents, scrolled to
  keep the caret in sight, the caret's blink. Laid out by JUCE's shaper
  through `kf::draw::Measurer`, so the caret sits where JUCE's sat. The
  system's typing (an accent held, Japanese, Chinese, Korean, dictation)
  and a screen reader reach it through `kf::ui::TextInput`, which the
  carrier hands on as JUCE's `TextInputTarget` and
  `AccessibilityTextInterface`. Held to JUCE's in an app test across three
  of Kalibre's boxes (a search box with its hint, the Articulation
  Manager's delay, right-justified and restricted, a narrow port box that
  scrolls): message for message, the caret to the pixel, 0 pixels apart
  drawn, heard the same. One difference, kept: letters from another font
  (家) are drawn at their own size, where JUCE's editor squeezed them to
  the first font's height. The search boxes, the delay and the Studio's
  ports use it; a slider's value and a track's name are typed into one
  (`Peer::startTyping`, as JUCE's `Label` showed its editor, so
  `kf::ui::Label` is editable). Every render identical; a letter typed and
  drawn 0.078 ms (JUCE's 0.102 ms, `ui.typeOwn`). `juce_uses.py --ui` text:
  23 in 2 files, the theme's colour ids and the question window's fields,
  which go with the window in layer 6.
- 13 December 2026, layer 6 begun: `kf::ui::Window`, the half of a window
  that's the same on every system: it carries a tree of Kalibre's views
  itself (no JUCE Component), draws them onto any canvas, and sends the
  mouse and keys by JUCE's rules (MouseInputSource, getComponentAt and
  hitTest, grabKeyboardFocusInternal, FocusHelpers, handleKeyPress),
  with a label's box typed into over it. Held to JUCE's in an app test
  that drives JUCE's own mouse dispatch through a stand-in for the
  system's window (so no window shows and none takes the keys): 50
  events, the same, in the same order, with the same places, counts and
  "moved". Writing it found that JUCE's carrier of Kalibre's views
  ignored a view's letting clicks through (a track's name caught the
  clicks meant for its header since layer 5): mended, a test failing
  first.
- 13 December 2026, layer 6, the Mac: `kf::ui::MacWindow`, an NSWindow
  carrying a `kf::ui::Window`, and `kf::draw::MacCanvas`, the Mac's own
  drawing (Core Graphics and Core Text, colours in sRGB and words in
  Lucida Grande as JUCE's). Held to: AppKit's own mouse, wheel and key
  events and the system's typing (Japanese composed and set) reaching
  Kalibre's views in an app test that never shows the window; its
  picture the same as the canvas's; Kalibre's controls drawn by the Mac's
  own drawing within 0.05% of pixels of JUCE's (the words' edges a touch
  lighter). Found on the way: colours set in the display's own space
  would have looked shifted on a wide-colour screen; they're sRGB, as
  JUCE's. Then the tip: JUCE's TooltipWindow's rules in the window
  itself, and on the Mac a window of its own beside the pointer, the
  same size and place as JUCE's. Then drag and drop: within a window
  as JUCE's DragAndDropContainer (37 events identical side by side), and
  files from the Finder as JUCE's peer took them. Then VoiceOver: an
  NSAccessibilityElement per view, found and read as JUCE's were (24
  controls identical side by side, and the same after a screen reader
  presses, steps, types and chooses a row).
- 13 December 2026, layer 6, the question window: `kf::ui::QuestionView`,
  Kalibre's own, asks every question in Kalibre in place of JUCE's
  `AlertWindow` (whose last tick boxes and text boxes go with it, ending
  layers 3 and 5). Laid out by `AlertWindow::updateLayout`'s sums, side by
  side with JUCE's for four questions: the same size and every part in
  the same place, to the pixel (JUCE rounds halves to even; so does it).
  Each of nine keys answered as JUCE's answered it; drawn 0 pixels apart,
  and 32 of 162,900 where more words are broken into lines. Its words in
  a box as the theme drew JUCE's (JUCE meant them see-through; the theme's
  box showed anyway, so it stays as the musician knows it). The UAT's rule
  (0133) held: the first box ready, its words chosen, "Verse" typed through
  the window replacing them. The guide's renders of questions draw it.
- 13 December 2026, layer 6: Windows' and Linux's halves. Each system draws
  with its own drawing, as the Mac's does: Windows with Direct2D and its
  words with DirectWrite (Verdana, JUCE's sans-serif there); Linux with
  Cairo and Pango, as GTK programs draw, in the first of JUCE's fonts the
  machine has. `kf::ui::WindowsWindow` is a Win32 window kept as a bitmap;
  `kf::ui::LinuxWindow` an X11 window kept as a Cairo picture, a small
  thread waiting for the X server's messages and the message thread reading
  them (only the message thread talks to Xlib). Both follow JUCE's peers
  for the mouse, the wheel's size (Windows half of 120 over 256 a notch,
  Linux 50/256), keys and typing, and put the tip where JUCE did. Tested
  by sending each system's own events to a window never shown; the
  controls' drawing compared with JUCE's on all three. Files dragged in:
  OLE's drop target on Windows, the XDND protocol on Linux. Not yet on
  Windows and Linux: input methods and the screen reader. Their
  tests only build and run on CI. Next: those, then layer 7.
- 13 December 2026, layer 6: Windows' and Linux's windows show their menus
  as the Mac's does (the app's, `setMenuShower`; each system's own menus
  stay behind `KALIBRE_OWN_MENUS`, layer 3), go full screen as JUCE's
  peers did, and take the system's input method: IMM32 on Windows (what's
  composed typed in place and underlined, as JUCE's peer did), XIM on
  Linux (IBus, fcitx, the Compose key; JUCE's had none). Linux's window
  works in points by the screen's scale as JUCE worked it out (`GDK_SCALE`,
  else dots per inch over 96). Left of layer 6: the screen reader on
  Windows (UI Automation) and Linux (AT-SPI); Wayland and drawing straight
  to the GPU wait for after the switch (X11 runs under Wayland through
  XWayland, as JUCE's windows do today).
- 13 December 2026, layer 6: Windows' screen reader. UI Automation's
  providers for Kalibre's own window (`kf::ui::WindowsAccess`), answering as
  JUCE's did for the same controls, compared with JUCE's own providers side
  by side in a test; a text box's words moved through by JUCE's rules,
  ported (`kf::ui::heard::textBoundary`) and proved against JUCE's at 2592
  places. JUCE's Linux windows had no screen reader, so Kalibre's lose
  nothing there; AT-SPI is left for after the switch, an improvement on
  JUCE. With that, layer 6 has what JUCE's windows had on all three
  systems; next, layer 2's remaining views, then the switch (layer 7).
- Layer 2 goes on (13 December): where words sit in their box is
  Kalibre's own (`kf::draw::Justify`, the same numbers as JUCE's
  `Justification`, every one of JUCE's names), in every view, 191 of
  JUCE's gone; which keys are held now too (`kf::ui::modifiersNow`, JUCE's
  `ModifierKeys::currentModifiers`: JUCE's asked while its windows carry
  the views, else what Kalibre's own window was last told), and choosing
  tracks and clips takes Kalibre's own modifiers. The pictures, drawn in
  software, are identical to the pixel (drawn on the card they're the
  card's, run to run). JUCE's window side: 875 uses in 83 files (views
  595), from 1,104.
- Layer 7 begun (13 December): the settings windows are switched. Each
  (Studio, Keys, the Plug-in Manager, Library Folders, the Articulation
  Manager) is `kal::SettingsWindow`: a window of Kalibre's own on each
  system, JUCE's `DocumentWindow` with `KALIBRE_JUCE_WINDOWS=on`. An app
  test opens four of them both ways and finds every pixel the same, the
  same title and size, and Command-W and Esc closing them. Their views
  were Kalibre's own already (layers 2 to 5), so nothing in them changed.
  Next: the browser, then the main window, which need layer 2's last
  views (the arrangement, the main window's own) moved first.
- Layer 2, the arrangement (14 December): `Arrange` is a view of Kalibre's
  own (its headers its children, its playhead each refresh of the screen,
  drops through `kf::ui::DropTarget` and `FileDropTarget`, which a
  `DropCarrier` hands JUCE's drags to). Its 22 tests and every drag test
  pass; the guide's pictures, drawn in software, are the same. JUCE's
  window side: 817 uses in 78 files (views 547).
- Layer 2, the devices' windows (14 December): the Clip Launcher's grid,
  the Drum Machine's pad rows and Drum Pads' tiles are views of Kalibre's
  own, in the device's window (still JUCE's `AudioProcessorEditor`, the
  shell a plug-in's window is too, which goes with JUCE's plug-in side in
  stage 6). Their tests pass, found as Kalibre's own views. JUCE's window
  side: 791 uses.
- Layer 2, the Lua tools' windows (14 December): ImGui's and gfx's are views
  of Kalibre's own, ImGui's frame drawn on Kalibre's own canvas (letters cut
  from its atlas once each). `View::pixelScale` tells a view the screen's
  density (a core test). The themes test's brightness is the same as JUCE's
  (0.26 and 0.78; 0.18 and 0.88). JSFX's drawing stays ysfx's own JUCE view
  until stage 6. JUCE's window side: 726 uses.
- Layer 7, DAW Battle Pass (14 December): its window is a `SettingsWindow`
  of Kalibre's own, the script's view straight in it (no JUCE editor
  between), Esc left to the game; an app test, failing first. Next: the
  windows that hold plug-ins' own (Morph's corners, Split's parts, the
  Plug-in Clip apart), the browser and the main window, which need JUCE's
  parts held in a window of Kalibre's own first.
- Layer 7, JUCE's parts in Kalibre's own window (14 December): a
  `kf::ui::Hosted` view is told its native parent and place by the window;
  `uikf::Foreign` is one, embedded by JUCE (`addToDesktop` with a parent).
  A core and an app test. Found on the way: since layer 5 an editable label
  was a plain label to a screen reader (the layer 1 count 70, under JUCE's
  74); now a text box, pressed to type, as JUCE's (77).
- Layer 7, the plug-ins' windows (14 December): the rack's ⧉, X/Y Morph's
  corners and Split's parts in `kal::PluginWindow`, a window of Kalibre's
  own holding the plug-in's window as JUCE's part; the plug-in told first,
  still in its window, as it closes (0186), the window kept a while (0115).
  Then the picture taker's window (0138), in front of the others
  (`inFront`, added to the window on each system). No JUCE window holds a
  plug-in now, but the main window.
- Layer 2, the device rack (14 December): `DeviceRack`, its plug-ins'
  panels and modulators are views of Kalibre's own; a panel hands a drop to
  its plug-in's window, which stays JUCE's (in its `PluginClip`, held by a
  `uikf::Foreign`) until stage 6. A test, failing first; the rack's tests
  reach it as Kalibre's own (API moves). The guide's pictures, drawn in
  software, the same. Found on the way: a question stepped the plug-ins'
  own windows aside only while they were JUCE's (since layer 7's plug-in
  windows; its test had failed since), now every `PluginWindow`; and on
  Linux a window of Kalibre's own said it was hidden until the X server
  had shown it (Build 794). JUCE's window side: 695 uses.
- Layer 7, the main window and the browser (14 December): the main window
  is Kalibre's own (`kal::MainWindow`: `MainView` straight in the system's
  window), JUCE's `DocumentWindow` behind `KALIBRE_JUCE_WINDOWS=on`; the
  browser, inside it, switched with it. Questions are asked over it in a
  small window of their own placed as they were inside it; the rack's
  swipes are watched in either window. App tests, failing first, the
  last a plug-in dragged with the mouse from the browser onto the rack in
  Kalibre's own window.
- Layer 7 done, the toolbox (14 December): its box in a pop-up window of
  Kalibre's own (`Options::popup`, `Window::setPopup`: taking all the input
  while it's open, as JUCE's modal window), JUCE's behind
  `KALIBRE_JUCE_WINDOWS=on`. Every window Kalibre shows is its own now;
  JUCE is left in the questions' small window, the menus (JUCE's
  `PopupMenu` off the Mac's own) and the plug-ins' own views, held as
  parts. Stage 5b's layers done; what `tools/juce_uses.py --ui` still
  counts (664 uses) is JUCE's way kept behind `KALIBRE_JUCE_WINDOWS=on`
  and JUCE's small types the views still take (`Rectangle`, `Colour`,
  `Point`, `Image`), which go in stage 6 with the switch.
- Layer 7, what the main window needs (14 December): a view's window and
  place on the screen (`Window::holding`, `screenAreaOf`), menus beside
  their buttons in Kalibre's own windows, the gate (while JUCE has
  something modal open, Kalibre's own windows' presses and keys go to it,
  as JUCE's did: a click on a settings window closes the toolbox), the top
  bar's timer watching Kalibre's own windows, and the arrangement's clip
  drag carried by whatever carries the arrangement. Core and app tests,
  failing first.
- Layer 2, the main window's frame (14 December), and with it layer 2
  done: `MainView`, a view of Kalibre's own holding the top bar, the
  transport, the arrangement, the lower zone and the browser, drawing and
  dragging the divider and the browser's edge, taking the window's keys;
  `MainComponent` is now only its JUCE carrier (and JUCE's drag carrier)
  until layer 7. A test, failing first; the guide's pictures, drawn in
  software, the same. What layer 2's count still holds goes with JUCE in
  stage 6 (plug-ins' windows, JSFX's and the Lua tools' graphics, the
  theme's LookAndFeel) or with layer 7 (the clip drag, the activity watch,
  the menu bar on Windows and Linux). JUCE's window side: 662 uses.
- Layer 2, the toolbox (14 December): its box is a view of Kalibre's own,
  in JUCE's small modal window until layer 7 (which needs a pop-up kind of
  Kalibre's own window: borderless, taking the keys, closed by a click
  elsewhere). Its pictures found `Pen::pathOf` joining a path's pieces
  after a closed curve (an extra stroke across the scissors); fixed, a test
  failing first. JUCE's window side: 682 uses.
