# The window's own views, menus, controls, text and windows (`kf::ui`)

**In one sentence:** everything in Kalibre's window that isn't the heavy
views (menus, questions, buttons, sliders, text boxes and the windows
themselves) made by Kalibre, so it answers as quickly as the heavy views do
and depends on no one else's framework.

**Status:** done (0197, stage 5b, all seven layers), and no JUCE: JUCE's
windows, menus and file panels gone in 0199 layer 7, piece 6, and JUCE
itself in piece 9 (20 December). Layer 1: what was to replace counted, and
JUCE's numbers measured. Layer 2: Kalibre's own keys, mouse and views
(`kf::ui`), carried on screen by JUCE's Component until Kalibre's own
windows (layers 6 and 7); the keys (`Keys`, Help > Keys...), the Meters tab
and the notation editor are Kalibre's own.
Layer 3: every menu is Kalibre's
own `kf::ui::Menu`, every question its own `kf::ui::Question` (asked in
Kalibre's own question window, `kf::ui::QuestionView`, since layer 6), every
file panel its own `kf::ui::FilePanel`. Layer 4: every button is
Kalibre's own `kf::ui::Button` (`HouseButton`), every tick box its own
`kf::ui::TickBox`, every slider and knob its own `kf::ui::Slider`, and
every list to choose from its own `kf::ui::ComboBox`, drawn by the theme's
`Look`. Layer 5: every box typed into is Kalibre's own
`kf::ui::TextBox` (the search boxes, the delay, the Studio's ports, a
slider's value, a track's name, a question's fields). Layer 6: Kalibre's
own windows on each system (`MacWindow`, `WindowsWindow`, `LinuxWindow`).
Layer 7: the settings windows, Battle Pass, every plug-in's own window,
the main window and the toolbox in them.
**Code:** `Source/Framework/Ui.*`, `Source/Framework/Menu.*`,
`Source/Framework/Question.*`, `Source/Framework/FilePanel.h`,
`Source/Framework/Controls.*`, `Source/Framework/TextBox.*`,
`Source/Framework/Window.*`, `Source/Framework/WindowMac.*`,
`Source/Framework/WindowWin.*`, `Source/Framework/WindowLinux.*`,
`Source/Framework/QuestionView.*` (no JUCE),
`Source/App/Uikf.*` (what the views ask of the system around them: menus,
questions, file panels, controls tied to settings; no JUCE),
`Source/App/MenusMac.mm`
(the Mac's own menus); the counting in `tools/juce_uses.py --ui`, the measures in
`tools/Bench.cpp` (`uiTimes`) · **Tests:** `Tests/Framework/TestUi.cpp`,
`Tests/App/TestOwnUi.cpp` · **Decision:** 0197

## What it does

Before stage 5b JUCE made Kalibre's window: each view was a JUCE
`Component`, its mouse and keys were JUCE's, its menus JUCE's `PopupMenu`,
its questions JUCE's `AlertWindow`, its buttons, sliders and text boxes
JUCE's, and its windows JUCE's. Stage 5b replaced them a layer at a time
(0197): the views, then menus and questions, controls, text, and the
windows, each behind a switch until it was at least as good; 0199 layer 7
took JUCE's ways out.

Layer 1 counts what's left to replace and measures JUCE's, before anything
changes:

- `python3 tools/juce_uses.py --ui`: JUCE's window side in Kalibre's own
  code, by the layer that replaces it (`--files` for each file).
- `KalibreBench out --ui`: how long a menu, a question, a settings window
  and a typed character take, from asked for to drawn (`ui.*`).
- App test "ui (0197, layer 1)": what a screen reader finds in the window,
  every control and whether it can say a name for it.

Layer 2 gives the views their own kind (`kf::ui`):

- `kf::ui::Key`: a key pressed, its modifiers and the character it typed. Its
  text ("command + shift + Z", "cursor left", "numpad 3") is JUCE's, written
  and read as JUCE's `KeyPress` writes and reads it, so the keys the musician
  chose in Help > Keys... (`Keys.json`) read the same. Proved on 2,324 keys
  against JUCE's own, and `Keys.json` written byte for byte as before.
- `kf::ui::Mouse` and `kf::ui::Wheel`: the mouse, in the view's own place.
- `kf::ui::modifiersNow()`: the keys and buttons held now, as JUCE's
  `ModifierKeys::currentModifiers`: what a window of Kalibre's own was last
  told with the mouse or a key (`noteModifiers`), or, when a view JUCE
  carries was told last (`modifiersToldBy (true)`, from `uikf::JuceView`),
  the app's source (`setModifiersSource`, JUCE's own). Until step 11 the
  app's source answered always, and JUCE hears only its own windows'
  events: a Shift-click in Kalibre's window read no Shift.
- `kf::ui::View`: a view's place, children, drawing (onto a `kf::draw::Canvas`),
  mouse, keys, and what a screen reader says of it (`Role`, a title, help).
- `View::themeChanged`: the colours changed (another theme, 0132); a view
  that set a colour of its own on something (a JUCE label's words) sets it
  again. Its carrier passes JUCE's `lookAndFeelChanged` on.
- `kf::ui::Menu` (layer 3, `Source/Framework/Menu.*`): what a menu holds, its
  items (words, a number answered when chosen or something done, greyed,
  ticked, a key written beside it, a colour, a submenu), separators and
  headings, by JUCE's rules: no separator first or twice running, a submenu
  with nothing in it greyed, separators not counted. Every menu in Kalibre
  is one, the menu bar's too. `uikf::show` shows it: on Windows and Linux as Kalibre's drawn
  menu (`kf::ui::DrawnMenu`, drawn-menu.md), on the Mac as the Mac's own
  (`NSMenu`, `Source/App/MenusMac.mm`); JUCE's `PopupMenu` was only in the
  tests (`uikf::toJuce`, `Tests/App/JuceMenus.h`) from layer 7 until
  piece 9 deleted them.
- `kf::ui::Question` (layer 3, `Source/Framework/Question.*`): what a question
  holds: its title and words, its fields (words to type, a list to choose
  from, a tick, a list of ticks that scrolls, a list of lines read through, a
  block of words, a panel of Kalibre's own) and its buttons (one taking
  Return, one Escape, any greyed). `uikf::ask` asks it inside the main
  window (0002), in Kalibre's own question window (`kf::ui::QuestionView`,
  layer 6), and answers
  with the button's number and the question as it was left: what was typed,
  chosen and ticked. Every question in Kalibre is one.
- `kal::SettingsWindow` (layer 7, `Source/App/SettingsWindow.*`): a
  settings window (Studio, Keys, the Plug-in Manager, Library Folders, the
  Articulation Manager, and DAW Battle Pass's) holding a view of Kalibre's own over the theme's
  ground: a window of Kalibre's own on each system (JUCE's
  `DocumentWindow` with `KALIBRE_JUCE_WINDOWS=on` until 0199 layer 7,
  piece 6, step 1), with JUCE's names
  (`setVisible`, `toFront`, `centreAroundComponent`), its smallest size, and
  closed by its close button, Command-W or Esc (`setClosedByEscape (false)`
  leaves Esc to the content: the Battle Pass's game). `snapshot` draws what it
  shows into a picture (the guide's).
- `kf::ui::FilePanel` (layer 3, `Source/Framework/FilePanel.h`): an Open or
  Save panel: open a file or several, choose a folder or several, or save
  one, with its title, where it starts and the kinds of file it shows. It's
  always the system's own panel (the Mac's, Windows', the desktop's on
  Linux): `uikf::FilePanels`, kept by what asks as JUCE's `FileChooser` was.
  On the Mac Kalibre makes the panel itself since stage 6 (0199 layer 5,
  `Source/App/OwnFilePanelsMac.mm`, no JUCE), set as JUCE's set it
  (`uikf::describeMacPanel` says how), Kalibre's windows waiting while it's
  open (a press there brings it forward); JUCE's way back
  (`KALIBRE_JUCE_FILE_PANELS=on`) gone in layer 7. On Windows and Linux too since 15 December
  (`Source/App/OwnFilePanelsWin.cpp`, `OwnFilePanelsLinux.cpp`, no JUCE):
  Windows' own dialog (`IFileOpenDialog`, `IFileSaveDialog`) on a thread of
  its own, set as JUCE's (`describeWinPanel` says how); on Linux zenity or
  kdialog, chosen and given its arguments as JUCE did
  (`describeLinuxPanel`), run by Kalibre on a thread of its own, closed
  with its panel; neither installed, Kalibre's drawn one (layer 7,
  `kf::ui::FileBrowser`, JUCE's drawn browser ported: [file-panel.md](file-panel.md)).
  Two differences, both for the better: Windows' dialog has Kalibre's
  window as its owner (JUCE's had none, so Kalibre's windows didn't wait),
  and on Linux the program gets Kalibre's main window to sit over, and the
  working folder and `WINDOWID` are the program's, not Kalibre's own. The answer is Kalibre's files (`kf::File`), none if cancelled. Every
  file panel in Kalibre is one. The test program holds the Mac's own open
  (`holdFilePanelsForTests`, `heldFilePanel`, `answerHeldFilePanel`).
- `kf::ui::Button` (layer 4, `Source/Framework/Controls.*`): a button, by
  JUCE's `Button`'s rules: a click is down and up on it (let go off it,
  none; dragged off and back, one); Return clicks it; greyed, nothing;
  `triggerClick` clicks it a moment later, shown held; one that toggles
  turns on and off, and in a radio group (its siblings with the same
  number) turns the others off first, each told as JUCE's are
  (`setToggleState (on, notify)`: `onClick`, then `onStateChange`, which
  hears only on and off, not the pointer over it as JUCE's did: nothing in
  Kalibre used that). A screen reader hears it as JUCE's: a button (one
  that toggles has a tick, "On" or "Off"), a radio button in a group, its
  words as its name unless given one, its tip as its help; press and
  toggle. `clickHeard` is for what's tied to it (a device's setting,
  `uikf::ButtonAttachment`, as JUCE's `ButtonParameterAttachment`).
- `kf::ui::TickBox` (layer 4): a tick and its words beside it, JUCE's
  `ToggleButton`: a click ticks and unticks it, Return too; a screen reader
  hears a toggle. `theme::TickBox` is one with JUCE's names (as
  `HouseButton`'s, from `theme::JuceNamed`); the Studio window's and the
  Export and Import windows' ticks are.
- `kf::ui::Slider` (layer 4): a slider or a knob, by JUCE's `Slider`'s
  rules: a linear one jumps to the pointer, a knob follows it up and to the
  right (250 points for the whole range, or as set); Ctrl, Option or Command
  held, by speed (JUCE's velocity mode, the pointer hidden and put back);
  double-click or Option-click for its default; the wheel 15% of the way a
  notch, at least a step; the arrow keys a step when it has the keys; its
  value typed into its box (Return keeps it, Escape doesn't, a click away
  keeps it). Each change told as JUCE's (`onValueChange`, at once or a
  moment later; `onDragStart` and `onDragEnd` around a gesture, a typed
  value or a reset one of its own). A screen reader hears a slider, its
  value in its words, and can set it. `kf::ui::ValueRange` is JUCE's
  `NormalisableRange`: an interval, a skew, or a device setting's own
  mapping. The box typed into is Kalibre's own `kf::ui::TextBox`, shown over
  it by the carrier (`Peer::startTyping`) as JUCE's `Label` showed its editor. `theme::Slider` is one with JUCE's names
  (`LinearVertical`, `TextBoxBelow`...); `uikf::SliderAttachment` ties it to a
  device's setting as JUCE's `SliderParameterAttachment`.
- `kf::ui::ComboBox` (layer 4): one of a list, by JUCE's `ComboBox`'s rules:
  a click shows the list beside it (`Peer::showMenu`, as wide as it, its
  items as high as its words' place, the chosen one ticked and under the
  keys), a choice takes the keys; the arrow keys move to the next item that
  can be chosen (none with a modifier held), Return shows the list; the
  wheel only when asked (a fifth of a notch an item), otherwise passed on.
  Items by id (0 is "none"), separators and headings; words not an item's
  leave nothing chosen. A change is told a moment later, once however many
  (`kf::AsyncUpdater`), at once, or not. A screen reader hears a combo box,
  its choice (read only), open or shut, and can open it. Kalibre's never
  take typed words. `theme::ComboBox` keeps JUCE's names.
- `kf::ui::Label` (layer 4): words in a box, as JUCE's `Label` draws them:
  its font (JUCE's own 15 high when none is set), its justification, inside
  its border (1, 5, 1, 5), squeezed and wrapped by JUCE's drawFittedText's
  rules (`kf::draw::fitText`), greyed with what holds it; its own colours or the look's. Typed
  into as JUCE's editable `Label` (layer 5: `setEditable`, `showEditor`,
  `isBeingEdited`, `onTextChange`): a track's name on a double-click. A
  screen reader hears an editable one as a text box, named by its words,
  pressed to open its box (JUCE's `editableText`; a label, else).
- The device rack (layer 2, `Source/App/DeviceRack.*`): `DeviceRack`, each
  plug-in's `RackPanel` (`DevicePanel` until 17 December, now the name of a device's own window) and the modulators are views of Kalibre's own,
  the rack carried in the lower zone, a drop target for plug-ins from the
  browser; a panel is one too, handing what's dropped on it to the
  plug-in's window (JUCE's `DragAndDropTarget` until stage 6: the words, the
  JUCE part it came from, the point in the window's own units, 0116). The
  plug-in's window is held in the rack's clip, a view of Kalibre's own,
  shrunk by a transform and cut by the window (0058; JUCE's `PluginClip`
  until stage 6, step 5d); the panel's told when it's put in a window
  (`parentHierarchyChanged`), and the plug-in's window opens then (0110). Sideways swipes over the rack are watched over a view
  (`watchSidewaysSwipes (kf::ui::View&, ...)`, whatever carries it on screen
  at the time).
- The main window's frame (layer 2, `Source/App/MainView.*`, 0002):
  `MainView` is a view of Kalibre's own holding the top bar, the
  transport, the arrangement, the lower zone and the browser as its own
  children; it draws the divider and the browser's edge, follows their
  drags, takes the window's keys (step input's numbers, then `Keys`), and
  says the song's name and Edited through `onTitle`. On Windows and Linux
  its menu bar is Kalibre's own `kf::ui::MenuBar` (layer 7; JUCE's sat in a
  `uikf::Foreign` before), its menus from `MainView::menuFor`, its names
  from `MainView::menuBarNames` (the Mac's menu bar has the same).
  `MainComponent` (from 0199 layer 7, piece 6, step 11 the tests' and
  tools' alone) was its JUCE carrier until piece 9 deleted it: it carried
  drags JUCE's way (`DragAndDropContainer`), questions were asked in it
  (`ui::setHost`), and JUCE's windows' mouse told the top bar's timer (a
  JUCE global listener). In the app the timer hears Kalibre's own windows alone
  (`Window::setInputWatch`, while Kalibre is in front, `kf::ui::inFront`).
- The toolbox (layer 2, `Source/App/ToolPicker.*`, 0092): `ToolBox` is a
  view of Kalibre's own (its tools' icons drawn with a `Pen`, the pointer
  lighting one, Esc closing it, `closeWindow` closing what it's in), shown
  since layer 7 in a pop-up window of Kalibre's own (`Options::popup`, set
  as `Window::setPopup`: no frame, a shadow, over the others, taking the
  keys; a click elsewhere closes it), JUCE's small modal window
  (`windowIsTemporary`) with `KALIBRE_JUCE_WINDOWS=on` until 0199 layer 7,
  piece 6, step 1; `ToolBox::open`
  finds the one open.
- `kal::MainWindow` (layer 7, `Source/App/MainWindow.*`, 0002): the main
  window, Kalibre's own on each system (`MainView` straight in the Mac's,
  Windows' or X11's window, no JUCE between; JUCE's `DocumentWindow`
  holding `MainComponent` with `KALIBRE_JUCE_WINDOWS=on` until 0199 layer 7,
  piece 6, step 1). As before: 1440
  by 900 (less on a smaller screen) in the middle of the main screen, no
  smaller than 900 by 560, every button, the song's name and Edited its
  title (`MainView::onTitle`), its close button quitting (Kalibre asks to
  save first), a key with nothing focused Kalibre's (`keysLeft`). The
  browser is in it, so it switched with it: its drags are the window's
  own (`Window::startDrag`), to the arrangement, the rack and the panels'
  plug-in windows (handed on by the panel). Questions are asked over it in
  a small window of their own, placed as inside it (under the top bar,
  across the middle; `ui::setHostView`), the plug-ins' windows in the rack
  stepping aside (each a `uikf::Foreign`'s part) and the window waiting
  (the gate); `uikf::askedOnScreen` finds the question. The rack's
  sideways swipes are watched wherever it is (`SwipeArea`: the system's
  view it's drawn in and its place there, JUCE's peer's or Kalibre's own),
  over its plug-ins' windows too. The settings windows open centred on it
  (`SettingsWindow::centreAround`); the top bar's message line is drawn at
  once while an export runs (`WindowSystem::drawNow`).
- `kal::PluginWindow` (layer 7, `Source/App/PluginWindow.*`): a plug-in's
  own window in a window of Kalibre's own (a `SettingsWindow`): the rack's
  ⧉ (0056), an X/Y Morph corner's (0114), a Split's part's, and the
  picture taker's (0138: in front, no close button, `SettingsWindow::Kind`;
  shown first, the plug-in's window opened once it's on the screen, 0110). The device's
  panel is held straight (JUCE's hosting's editor, the tests', is held
  by the tests themselves since stage 6, step 5d); the window takes its size when the
  plug-in resizes it, resizes it if it can be, no smaller than it allows;
  closed with the plug-in told first while still in it (0186), kept hidden
  a while before it's deleted (0115, `editors::retireOwn`). Esc is the
  plug-in's; the close button and Command-W close it. Every one there is
  (`PluginWindow::all`) steps aside while a question is asked
  (`ui::present`), as JUCE's windows holding a plug-in did.
- `kf::ui::Hosted` (layer 7, `Source/Framework/Ui.h`): a view the system
  draws itself, a native child placed by a window of Kalibre's own over
  where the view is: told its native parent (`WindowSystem::nativeParent`:
  the Mac's NSView, Windows' HWND, Linux's X11 window), its place in the
  window and whether it shows, each time one changes. `kf::ui::NativeChild`
  (a plug-in's view, [plugins.md](plugins.md)) is one; until 0199 layer 7,
  piece 6, `uikf::Foreign` (a JUCE part in a view) was one too, JUCE
  embedding it there (`addToDesktop` with a parent).
  Telling one may lay the window out again before it returns (as JUCE's
  `addToDesktop` told what held the part): `Window::placeHosted` then goes
  round again once its own telling is done, so the last place told is the
  one it has now (UAT 16 December). A Foreign followed its JUCE part's own
  `setBounds` and `setVisible` (a holder laying it out, as before), so the
  window put it at the holder's place; its places within `hostIn` were the
  window's and weren't followed. Before its place it's told the part of it
  that shows and how much it's shrunk (`Hosted::cutTo`, 0199 layer 7,
  piece 6), and again whenever either changes: every view holding it cuts
  it, as each cuts what's drawn in it, and every transform over it shrinks
  it (`Window::shownOf` says the same for any view: its area in the window,
  the part showing, its scale). A plug-in's own window in the rack is cut at
  the rack's edge and shrunk to fit this way, as JUCE's `PluginClip` did it
  (0058).
- A view is told when it, or a view holding it, is added to a parent or
  taken out, or its window is made (`View::parentHierarchyChanged`, JUCE's:
  told to it, then to each it holds, the last first; told once when it's
  kept on top or not, as JUCE's `setAlwaysOnTop` tells it). What waits to
  be in a window looks then (`Window::holding`): the rack's panel opens its
  plug-in's window once it's in one.
- The tip goes when the system says the pointer's not over the window
  (`WindowSystem::pointerHere`: another window above it, a Save panel, a
  Hosted view's native child), told it left or not, as JUCE's TooltipWindow
  asked where the pointer was (UAT 16 December). On Linux only a child
  window is seen; which window is above is the window manager's.
  `theme::Label` takes JUCE's colour ids, fonts and justifications.
- `kf::ui::NativeChild` (stage 6, 0199 layer 4,
  `Source/Framework/NativeChild.h`, `NativeChildMac.mm`, `NativeChildWin.cpp`,
  `NativeChildLinux.cpp`): a `Hosted` view whose native child Kalibre makes
  itself, for a plug-in to draw its own window in: an NSView (flipped) on
  the Mac, made at once; a child HWND on Windows, made the first time it
  shows; an X11 window on Linux (its own connection, never the window
  manager's), made the first time it's put in a window. `handle()`,
  `onMade`, `inWindow()` and `onFirstPlaced` (a plug-in is attached then,
  so it draws at the window's scale from the first; on the Mac told once
  it's first in a window, which a view put in a holder not yet in one
  waits for: the rack's plug-ins were black, UAT 16 December). Taken out of a window
  it's parked (Windows: a hidden window of its own; Linux: the root,
  unmapped), so the plug-in's window in it lives on. Deleted, it's taken
  out of its view first. Its pixels a point are the window's (Windows'
  DPI, Linux's as Kalibre's own window counts them), or told by whoever
  holds it (`setPixelsPerPoint`: a JUCE peer's scale). Cut and shrunk as
  its window tells it (`cutTo`, 0199 layer 7, piece 6). On the Mac a plug-in
  that draws with OpenGL at its shrunk size (JUCE's do, XO) has its surface
  made that size too, else it's drawn tiny in the corner of a full-size one:
  looked at 10 times a second for 5 seconds after its scale changes, then
  once a second, and made to follow at once when the scale changes again
  (`fitSurfaces`, `followShrinking`; UAT 22 December). As some draw again
  only when they're shrunk differently (ShaperBox 3), it's shrunk a fiftieth
  more for a tenth of a second when its surface is made that size
  (`Native::nudge`). It says how much it's shrunk (`shrunkTo`) and whether a
  height is what the screen had free below it lately (`hadRoomBelow`, the Mac
  only), for `PluginView::onlyForBeingShrunk`: a plug-in shown shrunk to fit
  (`shownToFit`, the rack's) that asks of itself to be the size it's shown at,
  or only as tall as the screen has room for, is refused. `stayBehind` (the Mac
  only) hides it and leaves it in the window once no view holds it, for a plug-in
  whose window can't be closed yet (`KeptViews`, 0235). On the Mac it sits
  in a clipping view of its own (cutting its layer too) whose bounds are
  scaled, so AppKit draws the plug-in's view smaller and hands it the mouse
  in its own points, and the view the plug-in is in keeps its own size, never
  resized by being shrunk (as JUCE's `PluginClip` did, gone in step 5d); on Windows a window
  region; on Linux an X shape (X's SHAPE extension, `libxext-dev`). Neither
  of those can scale another program's window: there the rack asks a VST3
  to draw smaller, or shows it at its size (0129, 0139), as before.
- `kf::ui::TextBox` (layer 5, `Source/Framework/TextBox.*`): a line to type
  into, JUCE's `TextEditor` line for line (and its `TextEditorKeyMapper`):
  the arrow keys, Home and End, with Shift to choose, by words with Option
  (Ctrl on Windows and Linux), to the ends with Command on the Mac;
  Backspace and Delete (a word back with Option); Command-A, C, X, V, Z,
  Shift-Z and Y; a click places the caret, Shift-click and a drag choose,
  a double-click a word, a triple-click the line; a right-click JUCE's menu
  (Cut, Copy, Paste, Delete, Select All, Undo, Redo). Undo goes back in
  JUCE's steps: a moved caret, a click or a fifth of a second's pause
  starts a new one. Restrictions (`setInputRestrictions`: how many, which
  characters), its justification, read only, a hint while empty, its own
  colours or the look's (`Look::textBoxColours`, drawn by
  `drawTextBoxBackground` and `drawTextBoxOutline`). Told a moment later,
  as JUCE's: `onTextChange` (each change), `onReturnKey`, `onEscapeKey`,
  `onFocusLost`. Its words, caret and chosen part are where JUCE's were
  (its border 1, 1, 1, 3 and indents 4, scrolled to keep the caret in
  sight), laid out by the drawing's own shaper (`kf::draw::measurer()`), so
  kerning, letters joined and right-to-left words put the caret where the
  letters are. The caret blinks every 380 ms while it has the keys. One
  line, unless `setMultiLine (true)` (0216, Kalibre's own, no JUCE behind it):
  then Return starts a new line, words wrap at the box's width, Up and Down
  move by rows (keeping their place across), the wheel scrolls, and
  `contentHeight`, `visibleHeight`, `scrollPosition` and `onScroll` tie it to a
  scroll bar. Line ends of other systems become "\n". The whole page is laid
  out again at each change (2,000 lines: about 30 ms in a debug build).
  `theme::TextBox` keeps JUCE's names and colour ids.
- `kf::ui::TextInput`: what a box typed into says to the system's typing
  and to a screen reader (JUCE's `TextInputTarget` and
  `AccessibilityTextInterface` in Kalibre's words). The carrier
  (`uikf::JuceView`) is the system's `TextInputTarget` for it, so an
  accent held down, Japanese, Chinese and Korean input, dictation and the
  emoji picker type into it as into JUCE's editor, and a screen reader
  reads, chooses and sets its words. `Peer::textSaid`, `textChosenSaid`,
  `typingChanged` and `endComposing` tell the system.
- `kf::ui::clipboard()`: the clipboard's words, the one the app set
  (`setClipboard`); without one, a clipboard of Kalibre's own in the
  program alone, as the core tests use.
- `kf::ui::systemClipboard()` (`Clipboard.cpp`, `ClipboardMac.mm`,
  `WindowLinux.cpp`; 0199 layer 7, piece 6, step 11): the system's own, as
  JUCE's `SystemClipboard`: the Mac's general pasteboard's string; Windows'
  `CF_UNICODETEXT`; on Linux X11's CLIPBOARD and PRIMARY, held by a window
  of no size on the windows' connection, answering UTF8_STRING, STRING and
  TARGETS as Kalibre's messages are read, and reading another program's
  CLIPBOARD then PRIMARY, UTF-8 then STRING, waiting up to 200 ms for each.
  The app sets it (in `theme::JuceLook` until piece 7). One difference from
  JUCE: STRING is Latin-1 (X11's rule) where JUCE sent UTF-8's bytes.
  Proved: 12 kinds of words copied by one and read by the other each way
  on the Mac and Windows; on Linux asked for five ways by another program,
  and another program's copy read, the same as JUCE's (TestOwnSystem.cpp);
  the Mac's pasteboard put back afterwards.
- `kf::ui::ScrollBar` and `kf::ui::Viewport` (layer 4): a scroll bar and a
  scroll view, JUCE's line for line. The bar shows only when asked for and
  there's something to scroll (unless it doesn't hide); its thumb is never
  shorter than twice its thickness; a click beside the thumb goes a page,
  held it goes on after 400 ms, every 40 ms, until let go; the wheel moves
  ten steps a notch (at least one); arrows, Page Up and Down, Home and End
  move it. Moves are told a moment later (`kf::AsyncUpdater`). The view
  holds one view of Kalibre's (not owned), shows its bars when it's bigger,
  in three passes as JUCE's (the content may change its size when the bars
  take room), scrolls by the wheel (14 pixels a step, Shift sideways,
  Option, Control and Command left for others) and the keys, and tells
  `onVisibleAreaChanged`. The theme draws the bar (8 wide, V4's). A JUCE
  part inside (a plug-in's window, the drum machine's rows) goes in a view
  through `uikf::JuceChildren`. `theme::ScrollBar` and `theme::Viewport`
  keep JUCE's names (`getViewArea` as a JUCE rectangle).
- `kf::ui::ListBox` and `kf::ui::ListBoxModel` (layer 4): a list, JUCE's
  `ListBox` line for line. Rows are views made only for those in sight and
  used again as it scrolls (in a `kf::ui::Viewport`); chosen rows are a
  `kf::ui::RowSet` (JUCE's `SparseSet`). A click chooses (Command flips one,
  Shift a run, right-click keeps what's chosen, a chosen one among several
  is chosen alone on letting go), arrows, pages, Home, End (with Shift for
  several), Return, Delete and Command-A as JUCE's; a row dragged asks its
  model for words and hands them to JUCE's `DragAndDropContainer`
  (`Peer::startDrag`, the rows' picture as JUCE makes it) until layer 6. A
  screen reader finds its rows as a table (`View::listRowCount` and
  friends): each row's name and tip from the model, chosen or not, one or
  several, focus, press and toggle; it's told when the choice changes and,
  50 ms after scrolling, that its rows did. `theme::ListBox` and
  `theme::ListBoxModel` keep JUCE's names: a model draws with a `Pen`, hears
  clicks as `uikf::Event`, gives drags as JUCE's `var`; its tips and row
  names are Kalibre's `String`.
- A screen reader is told when a slider's value, a toggle's tick or a
  combo box's choice changes (`Peer::valueSaid`), as JUCE's are.
- `kf::ui::Look`: how controls look and measure, the app's: `theme::LookAndFeel`
  is one, made the look of Kalibre's controls when it's made, so a button
  is drawn as JUCE's `TextButton` was in Kalibre's theme, pixel for pixel.
  Since 0199 layer 7, piece 6, step 11 it asks JUCE for nothing: a menu's
  sizes are LookAndFeel_V4's sums, a question's fonts V4's (18 bold, 16,
  14 high, by `ofHeight`), a tip is laid out as JUCE's `TextLayout` laid it
  out (`theme::layOutTip`), and the colours JUCE's colour ids gave it are
  the theme's own. What JUCE still draws (the tests' and tools' JUCE
  controls, and the app's JUCE application class until piece 7) has
  `theme::JuceLook` (`JuceLook.h`): Kalibre's look and JUCE's
  LookAndFeel_V4 in the theme. Made, it tells Kalibre's half what JUCE
  carries (`uikf::carryByJuce`: JUCE's modal parts, its keys held) and
  calls `uikf::setUpSystem()`, Kalibre's own: the system's clipboard, the
  modal gate for the system's Open and Save panels (and JUCE's modal parts
  through the carriers), and the windows' menus. The app's own start
  calls it in piece 7. **The main window makes the look** when there is none
  (`MainWindow::look`, 21 December): piece 7 had left it out of the app's
  start, and Builds 905 to 933 drew the framework's plain controls. With no
  look, controls are plain and words are measured roughly
  (`PlainMeasurer`): if Kalibre ever looks like that, no look was made.
  Tests and tools make their own (`testing::TheLook`), so only "window (UAT
  21 December)…" opens the window as the app does.
- A view's own look (`View::setLook`, JUCE's `Component::setLookAndFeel`):
  it and what it holds are drawn with it in place of the app's; a control
  asks `kf::ui::lookFor`, which finds the nearest view up from it that has
  one, else the app's. Instant Virtual Instrument's window keeps its own
  colours and sizes this way (0199, layer 4). Tips and questions keep the
  app's look.
- `theme::HouseButton` (`Source/App/Theme.*`): Kalibre's button, a
  `kf::ui::Button` with the house's rules over it: Space and Return press it
  only when Tab brought it the keys (a click doesn't take them), Escape lets
  them go, a right-click can do something of its own. It keeps JUCE's names
  for what the views call, but takes nothing of JUCE's (step 11: a value
  set quietly is the control's own `false` or `Notify::none`, not JUCE's
  `dontSendNotification`; a list's rows chosen are `kf::ui::RowSet` and a
  drag's description its words; a label's colours its own setters). A
  child like any other (`add (button)`, or `jucePart.add (button)`); a
  test that puts one in a JUCE Component carries it in a `uikf::JuceView`
  of its own. Like JUCE's, it's hidden until added.
- `View::mouseWheel`: a wheel a view doesn't use goes on to its parent, as
  JUCE's (a view that uses only some calls `passWheelOn()`).
- `View::setEnabled` (layer 4): greyed, it and its children (JUCE's
  `setEnabled`); `View::setMouseClickGrabsKeyboardFocus`;
  `View::setClickOutsideTakesKeys` (Kalibre's own, 0251: a click anywhere
  outside it takes the keys back, even where nothing clicked takes them);
  `View::focusCause` (Tab, a click, or asked for); `View::tickState` and
  `View::toggle` for a screen reader's tick.
- `kf::ui::Peer`: what carries a view on screen: Kalibre's own window
  (layer 6). Before that it was `uikf::JuceView`, a JUCE Component for each
  view, kept for the tests until 0199 layer 7, piece 9.
- `kf::ui::Window` (layer 6, `Source/Framework/Window.*`): a window of
  Kalibre's own, its half that's the same on every system. It carries a
  tree of views itself (every view's `Peer`), draws them onto any canvas
  (each in its place, clipped to it, only the part asked for), and sends
  the mouse and keys where JUCE sent them: the front-most view under the
  pointer that takes clicks (one that lets them through takes them only
  where a child of it would), enter and exit, a move before a press
  somewhere new, a press kept by its view until let go, a click's count
  (400 ms, within 8 points), "moved" after 4 points or 0.3 s held, the
  double-click after the second let go, the wheel passed on to the
  parents and an inertial spin kept to the view the fingers left, a move
  told again a moment after a wheel. The keys: to the view holding them,
  then its parents, then Tab (by place, top then left, round to the
  start), then `keysLeft` (the app's own keys); taken on a click (by the
  view, or what holds it), away from what's greyed, hidden or taken out.
  A label's box typed into shows over it and closes as JUCE's Label's
  editor. The system's half, `kf::ui::WindowSystem`, draws it and tells
  it of the mouse and keys; the core tests drive it with none.
  For the main window's switch (layer 7): `Window::holding (view)` finds
  the window of Kalibre's own a view is in (none if JUCE carries it) and
  `screenAreaOf` its place on the screen there; `Window::setGate` holds
  every window's press, wheel and keys back while the app has something
  modal open (JUCE's modal components: a question, the toolbox, a menu),
  telling it instead, as JUCE's `ComponentPeer` did, the pointer's moves
  not told to the views meanwhile; `Window::setPopup` makes one window of
  Kalibre's own (the toolbox's, `Options::popup` on each system: the Mac's
  borderless window that can still take the keys, at the menus' level;
  Windows' `WS_POPUP` with a drop shadow, topmost; X11's override-redirect,
  taking the keys once it's on screen) take all the input while it's open,
  as JUCE's modal ones: a press or the wheel in another window closes it
  and goes no further, a key there is its, and giving up the keys (a click
  in another app) closes it a moment later. Since stage 6 (0199 layer 5)
  the pop-up is one of a stack, `Window::addModal` and `removeModal` (the
  last added on top, `Window::modal()`): a question over Kalibre's own main
  window is another (`uikf::ask`: a window of Kalibre's own, no frame, a
  shadow, placed as inside the main window, `ui::ownQuestionPlace`, the
  plug-ins stepping aside, `ui::pluginsAside`), a press elsewhere bringing
  it to the front and it staying when it gives up the keys (with
  `KALIBRE_JUCE_WINDOWS=on`, or JUCE's main window, it was JUCE's window,
  until 0199 layer 7); `Window::setInputWatch` is told of
  every move, press, drag and wheel (the top bar's timer, 0091), and
  `Window::pressesSoFar()` counts every press in any of them (a plug-in
  apart's window goes back over Kalibre's on each, as JUCE's global mouse
  listener heard them; 0199 layer 7, piece 6, step 11).
  `Window::activeWindow()` is the one holding the keys (JUCE's
  `getActiveTopLevelWindow`, which saw only JUCE's windows): one its
  system said has them, one at a time (another told so loses them), and
  shown; a window starts able to take keys before it's told, which isn't
  in front (Linux with no window manager never told an old one it had lost
  them: Build 907), and
  `screenArea()` where its views are: the X/Y Morph's and the splits'
  plug-in windows open a step along from it. A view
  can start a drag carrying a picture drawn for it (`Peer::startDragOf`,
  the arrangement's clip on its chip, 0098), JUCE's `DragAndDropContainer`
  carrying it while JUCE's window does.
- `kf::ui::WindowsWindow` (layer 6, `Source/Framework/WindowWin.*`): Windows'
  half, a Win32 window kept as a bitmap Direct2D draws into
  (`kf::draw::D2DCanvas`), told of the mouse (left, right, middle and side
  buttons, held while dragged; the wheel as JUCE's: half the system's 120
  over 256, sideways the other way), the keys (`WM_KEYDOWN` for those that
  type nothing, `WM_CHAR` for those that do, a number pad's digits by
  their scan code; with Ctrl or Alt the key's own character) and typing
  (a text box with the keys takes the characters first). Its tip is a
  window of its own placed by JUCE's rules. Files dragged in from Explorer
  come through OLE (`IDropTarget`, `CF_HDROP`) to the view that takes them,
  as JUCE's peer sent them. The system's input methods (IMM32, as JUCE's
  peer used): what's composed typed in place and underlined, then what's
  settled on put in its place, the list of choices beside the caret.
  Full screen as JUCE's peer (no frame, the whole of its screen, back as
  it was). Its menus are shown by the app (`WindowsWindow::setMenuShower`,
  Kalibre's menus as everywhere else). Its screen reader (Narrator, NVDA,
  JAWS) through UI Automation (`kf::ui::WindowsAccess`,
  `Source/Framework/AccessWin.*`): the window the root, every heard view a
  child of it in `heardInOrder`'s order, each answering its control type,
  name, description, help and state as JUCE's `AccessibilityNativeHandle`
  did, with the patterns JUCE's carrier gave it (Invoke, Toggle, Value,
  RangeValue, SelectionItem, ExpandCollapse, and Text for a box's words,
  moved through by letter, word and line by `kf::ui::heard`'s port of
  JUCE's `AccessibilityTextHelpers`). Not as JUCE's: a list's Selection,
  Grid and Scroll patterns (its rows are each chosen through their own).
- `kf::ui::LinuxWindow` (layer 6, `Source/Framework/WindowLinux.*`): Linux's
  half, an X11 window kept as a Cairo picture (`kf::draw::CairoCanvas`),
  told of the mouse (buttons 1 to 3 and the side buttons; the wheel's
  notch 50/256, as JUCE's), the keys by their KeySym (letters in
  capitals, Ctrl as Command) and typing. A small thread only waits for the
  X server's messages; the message thread reads them. Its tip is a window
  the window manager leaves alone, placed by JUCE's rules. Built where
  X11, Cairo and Pango's headers are (`KF_HAS_OWN_WINDOW_LINUX`). Files
  dragged in from a file manager come by the XDND protocol (`XdndAware`
  5; the `text/uri-list` asked for on entering, the moves answered, the
  drop finished). In points, not pixels: the screen's scale as JUCE
  worked it out (`GDK_SCALE`, else its dots per inch over 96, rounded).
  The system's input method through XIM (IBus, fcitx, or X11's own for
  accents and the Compose key), which JUCE's window had not: what it
  composes it shows itself, then types in. Full screen as JUCE's
  (`_NET_WM_STATE_FULLSCREEN`). Its menus are shown by the app
  (`LinuxWindow::setMenuShower`). No screen reader yet: JUCE's Linux
  windows had none either; AT-SPI would be past it.
- `kf::ui::MacWindow` (layer 6, `Source/Framework/WindowMac.*`): the Mac's
  half, an `NSWindow` whose view draws with the Mac's own drawing
  (`kf::draw::MacCanvas`) and tells the window of the mouse (left, right
  and other buttons, drags, the wheel sized as JUCE's: a notch 10/256, a
  trackpad's 0.5/256 a point; a pinch), the keys (by their characters,
  letters in capitals, the arrows, pages, F-keys and the number pad in
  Kalibre's codes; Command keys to the views before the menu bar) and
  the system's typing (`NSTextInputClient`: when a text box has the keys
  and no Command or Ctrl is held, the system types first: accents held,
  Japanese, Chinese and Korean composed in place and underlined, then
  set; where its caret is, for the system's list of choices). Its menus
  are shown by the app (`MacWindow::setMenuShower`: Kalibre's menus, as
  everywhere else). Titled, closable, resizable, full screen; shown
  without taking the keys unless asked. Kept in front of the others when
  asked (`Options::inFront`, JUCE's `setAlwaysOnTop`: the floating level
  on the Mac, `WS_EX_TOPMOST` on Windows, `_NET_WM_STATE_ABOVE` on Linux;
  layer 7, a plug-in's picture being taken). Bare when asked
  (`Options::bare`, 0199 layer 7, piece 6: a plug-in apart's helper's
  window): no frame, title, shadow or place in the taskbar, not over the
  others, taking the keys, as JUCE's peer with no flags (Windows: a popup
  tool window; Linux: Motif's no-decorations hint, not in the taskbar,
  JUCE's window type for it); on the Mac a non-activating panel,
  see-through, on every Space, as the helper's own panel was. Its tip (`Window::setTipDelay`,
  `WindowSystem::showTip`): JUCE's `TooltipWindow`'s rules, looked at
  every 123 ms (shown once the pointer rests 600 ms, not where it was
  pressed, hidden by a press, the wheel or leaving; the next at once
  while one shows), drawn by the look (`Look::tipSize`, `Look::drawTip`)
  in a window of its own beside the pointer, as JUCE's
  `getTooltipBounds` placed it. Drag and drop: `DragItem`, `DropTarget`
  (JUCE's `DragAndDropTarget`) and `FileDropTarget` (its
  `FileDragAndDropTarget`). `Window::startDrag` carries a drag as JUCE's
  `DragAndDropContainer` (its picture a `draw::List` drawn see-through
  over everything, following the pointer; the first interested target
  up from the pointer told it entered, moved, left, dropped, after the
  source is told of the mouse; Escape ends it; a list's rows dragged
  through `Peer::startDrag` at 60%). Files from the system go through
  `Window::filesDragMove`, `filesDragExit` and `filesDropped` by JUCE's
  `ComponentPeer::handleDragMove` (the drop told a moment later); on the
  Mac the view takes file URLs from the Finder. Not as JUCE's: the
  picture stays inside its window (JUCE's could leave it; Kalibre's drags
  are all within the main window), and Escape doesn't take the keys
  from the view that has them. A screen reader (VoiceOver) finds it as
  it found JUCE's (`Window::heardInOrder`, `WindowSystem::heard` and
  `viewGone`; on the Mac an `NSAccessibilityElement` per view): one list
  under the window in JUCE's order (the content, then each showing
  view by its place, greyed ones too, those not heard left out: a view
  marked unheard, a list's holder of rows and a spare row past its end,
  as JUCE ignored them), each
  with JUCE's role, subrole, title, label, help, value and actions
  (press, show menu, step a slider, set a text box's words, a list's
  rows and those chosen), and told of changes (value, title, chosen
  words and rows, layout, the keys). Nothing uses it yet (layer 7 switches
  windows over).
- `kf::ui::QuestionView` (layer 6, `Source/Framework/QuestionView.*`): a
  question's window, Kalibre's own, in place of JUCE's `AlertWindow`: laid
  out by `AlertWindow::updateLayout`'s sums (its width from the words, the
  title and words broken into lines, balanced when there are more than
  expected; each field below with its label above it; more words in a box
  of their own; the buttons centred along the bottom, as wide as their
  words), drawn as `LookAndFeel_V4::drawAlertBox` drew it, in the look's
  colours and JUCE's alert fonts (`Look::questionStyle`). Its fields are
  Kalibre's own text boxes, lists, ticks and scrolled lists. A button's key
  clicks it, Escape answers 0 when no button takes it, Return clicks the
  only button; dragged by its background, kept inside its parent. With
  nothing to type in, the keys go to `readyButton()`, ringed: Return's
  button, else the first. Lines are balanced a letter's width at a time,
  each letter measured whole (a byte of one is no text: About Kalibre
  crashed, 21 December).
  `answered()` is the question as it's left. `uikf::ask` shows it over the
  main window as it showed JUCE's (`ui::present`: plug-ins step aside, the
  rest waits for the answer, the first box to type in ready with its words
  chosen, 0133); `uikf::askedIn` finds it (tests, renders).

The screens (`Screens.h`, 0199 layer 7, piece 6, step 11), as JUCE's
`Desktop::getDisplays` found them: `kf::ui::screens()`, the main one
first, each a `Screen` with its whole area and usable area in points
(`area`, `userArea`; `usable()` in whole points, JUCE's `userArea`), its
pixels, scale, dots per inch, whether it's the main one and its notch's
insets (`safe`); `mainScreen()`, `screenAt (point)` (the one it's on, or
the nearest middle) and `screenFor (rectangle)` (the one most of it is
on). `pointerNow()` is where the pointer is in points, `buttonsHeldNow()`
whether a button is held, asked of the system, and `inFront()` whether
Kalibre is the program in front. On the Mac, NSScreen's (flipped from the
main screen's top, its visible frame usable); on Windows each monitor and
its work area in pixels, scaled by its dots per inch over 96 and laid out
in points side by side as JUCE lays them (`inPoints`, JUCE's
`updateToLogical`: the one at 0, 0 first, each touching it placed from
it); on Linux XRandR's outputs (`libxrandr-dev`; else the work area, else
the whole display), the whole screen usable, as JUCE's.

## How to use it

A view of Kalibre's own:

```cpp
class MetersView : public kf::ui::View, private kf::Timer
{
    void paint (kf::draw::Canvas& c) override { Pen g (c); draw (g); }
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    bool keyPressed (const kf::ui::Key& k) override { return k == kf::ui::Key::space; }
};
```

On screen, in a JUCE parent: `uikf::Carried<MetersView> meters { c };` is a
JUCE Component carrying the view (`meters.get()` is the view). A heavy
view says so itself, `setDrawnOnCard (true)`, and is drawn on the graphics
card when that's quicker, carried alone or inside another view (the lower
zone's piano roll and meters).
A view's children are carried by children of the carrier, made as they're
added. The controls that were JUCE's inside a Kalibre view (until layer 4
made them Kalibre's) go in through a `uikf::Children jucePart { *this };`
member, declared after them (`uikf::JuceChildren`, which held JUCE's own,
went with step 11): `jucePart.add (button)` in place of
`addAndMakeVisible`, `jucePart.add (button, false)` in place of
`addChildComponent`; the layout goes on calling `button.setBounds` and
`setVisible` as before. `uikf::area (view)` gives a view's place as JUCE's
rectangle, `uikf::place (child, rect)` places a child view from one.
Mouse code written for JUCE's `MouseEvent` reads Kalibre's `Mouse` through
`const uikf::Event e (m);`, with JUCE's names (`e.x`, `e.mods`,
`e.getPosition()`, `e.getDistanceFromDragStart()`), whole pixels rounded as
JUCE rounds them: the piano roll's rules (0009) moved without a change.
A view sets its pointer with `setMouseCursor` (one of the system's, or a
picture of its own: the tools' pencil, scissors and so on), asks for each
refresh of the screen with `onEachFrame` (a playhead), and in a test or the
benchmark `uikf::find<PianoRoll> (window)` finds a view, carried or not. `uikf::toKf` and `uikf::toJuce` turned keys, modifiers and the mouse
from JUCE's into Kalibre's and back, at the edges that were still JUCE's.
From step 11 the two halves were apart: `Uikf.h` is Kalibre's (the `Event`,
`area` and `place`, menus shown at a place, beside a view or as a list,
questions, file panels, the attachments, `screenArea`), with no JUCE;
`UiJuce.h` was JUCE's (the carriers, menus beside a JUCE Component, JUCE's
questions to compare with, `ui::setHost` and `ui::present` for a JUCE main
window), the tests' alone, until 0199 layer 7, piece 9 deleted it. The JUCE
half told Kalibre's what it carried through `uikf::carriers()`, once a JUCE
carrier or `theme::JuceLook` was made (`carryByJuce`): a carried view's place, its menus beside its carrier,
questions asked in a JUCE window, plug-ins JUCE holds stepping aside, JUCE's
windows told of the pointer while a drawn menu is open, the system's
window and area a carried view is in (`nativePlace`: Kontakt's drop, a
sideways swipe, the rack's clip), drawn at once (`drawNow`: the top bar),
told the theme changed JUCE's way (`lookChanged`: the text size), a key
typed in its window (`keyToWindow`: a plug-in apart's unused keys); JUCE's
windows' presses counted with Kalibre's own
(`Window::notePressElsewhere`). With JUCE gone those are empty, and
Kalibre's own answer holds. A device's
panel carried by JUCE (`editors::Carrier`, the test program's JUCE
editors, JUCE's windows retired) was `EditorsJuce.h`, until piece 9 deleted
the tests' JUCE half; `Editors.h` is Kalibre's.

A view keeps JUCE's names where it has JUCE's meaning (`getWidth`,
`getHeight`, `setSize`, `setVisible`, `repaint`), so a view's code moves
across with few changes, as kf::String did.

A menu, shown beside a button, answered with what was chosen:

```cpp
kf::ui::Menu m;
m.addItem (1, "Rename");
m.addItem ("Delete", [this] { remove(); });   // done when chosen
m.addSeparator();
m.addSubMenu ("Colour", colours);
uikf::show (m, &button, [this] (int chosen) { if (chosen == 1) rename(); });
```

A question, asked in the window, answered with what was typed:

```cpp
kf::ui::Question q ("Track Delay", "Milliseconds. Negative plays the track early.");
q.addText ("ms", "0");
q.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
q.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
uikf::ask (q, [this] (int r, const kf::ui::Question& asked)
{
    if (r == 1) setDelay (asked.text ("ms").getDoubleValue());
});
```

A panel of Kalibre's own goes in with `q.addView (panel)`; a button of the
panel's own closes the question with `q.closer()` (File > Export...'s
buttons). `uikf::toJuce (q)` gives JUCE's window without asking (renders,
tests).

A file panel, kept by what asks (`uikf::FilePanels chooser;`, a member):

```cpp
chooser.open ({ kf::ui::FilePanel::Kind::open, "Import", folder, "*.wav;*.mid", true },
              [this] (const kf::ui::FilePanel::Chosen& fc) { for (auto& f : fc.getResults()) bringIn (f); });
```

`uikf::show (m)` opens it at the pointer, `uikf::show (m, view)` beside a
Kalibre view, `uikf::showAt (m, screenArea)` beside a place on screen,
`uikf::showAtPointer (m, component)` at the pointer over a component. The
answer is 0 when nothing was chosen; the chosen item's action runs first,
after the menu has gone, as JUCE's.

Keys, written and read:

```cpp
kf::ui::Key undo ('z', kf::ui::Modifiers::command);
undo.description();                                   // "command + Z" on the Mac, "ctrl + Z" elsewhere
kf::ui::Key::fromDescription ("shift + cursor up");   // as JUCE reads it
```

To count and measure:

```sh
python3 tools/juce_uses.py --ui            # by layer
python3 tools/juce_uses.py --ui --files    # by file
./build/KalibreBench_artefacts/Release/KalibreBench out --ui
```

## Threads

The message thread, as JUCE's.

## Each system

A key's text is each system's as JUCE has it: "option + command + " on the
Mac, "alt + " elsewhere, and the Command modifier is Ctrl on Windows and
Linux. A right-click opens a menu everywhere, and a Ctrl-click on the Mac.
Kalibre's key codes are the same on every system (JUCE's are each system's
own); the bridge turns one into the other. A key a system hasn't (the Mac's
Insert) stays as JUCE has it.

A key let go is told as JUCE's windows tell it (`keyStateChanged`, and
`isHeldNow` for which are held, 0199 layer 4): on the Mac from `keyUp`,
and a modifier pressed or let go forgets every key (`flagsChanged`, as
JUCE's); on Windows from `WM_KEYUP`; on Linux from `KeyRelease`, a
release the server makes for a held key's repeat skipped, as JUCE's. Every
key is forgotten when the window gives up the keys.

A window of Kalibre's own has each system's half: `MacWindow` (AppKit),
`WindowsWindow` (Win32) and `LinuxWindow` (X11), each tested by sending it
the system's own events without showing it (Linux's under `xvfb-run`).

The counts are the same everywhere. `ui.*` needs a screen (menus and windows
do), so it's left out under CI's Linux without one.

## Switches and settings

- The Mac's own menus, by default since 14 December (0199 layer 2; JUCE's
  way back, `KALIBRE_JUCE_MENUS=on` or `KALIBRE_OWN_MENUS=off`, gone on 18
  December, layer 7: the tests compared with JUCE's through
  `Tests/App/JuceMenus.h` until piece 9): every
  menu Kalibre opens (right-clicks,
  buttons' menus) is the Mac's own, drawn by the Mac, in place of JUCE's
  drawn one, and so is the menu bar (`uikf::setMacMenuBar`): Kalibre's
  menus, each made again as it opens (its ticks and greyed items as they
  are now), with Kalibre's keys written beside the items, which JUCE's menu
  bar never showed. The keys stay Kalibre's (Help > Keys...): the menu bar
  writes them but doesn't take them. The musician tried it in stage 6's
  UAT (16 December). In the test program
  (`uikf::holdMenusForTests`) a menu is held open, not put on the screen,
  as an NSMenu holds the program until a person answers it: answered 0
  when another opens or it's let go of (`uikf::dismissMenus`), chosen in
  with `uikf::chooseInHeldMenu`; `uikf::menuOpen` says whether one is open,
  either kind. Windows' and Linux's menus were JUCE's until stage 6's
  layer 5 (Kalibre's drawn ones since, [drawn-menu.md](drawn-menu.md)).

- `KALIBRE_JUCE_WINDOWS=on` (layer 7) brought JUCE's `DocumentWindow`s back
  for the settings windows, the plug-in windows, Battle Pass, the toolbox and
  the main window. Gone in 0199's layer 7 (piece 6, step 1): every window is
  Kalibre's own (`MacWindow`, `WindowsWindow` or `LinuxWindow`), whatever the
  switch says (the test "stage 6 (0199, layer 7): every window is Kalibre's
  own…"), and the app on Linux needs X11's, Cairo's and Pango's headers to
  build. The tests that compared a settings window with JUCE's made JUCE's
  themselves (`Tests/App/JuceWindows.h`, `testing::JuceWindows`, through
  `SettingsWindow::otherWindowForTests`, never set in Kalibre) until piece 8.

The keys, the views and the menus' contents are Kalibre's own with nothing to
switch: they were proved the same as JUCE's (keys key for key, `Keys.json`
byte for byte, the views pixel for pixel, each menu item for item) before
they moved.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| The screen-reader test finds no controls | JUCE gives a view's screen-reader side only once it's in a window on screen | The test puts the window on screen; under CI's Linux, `xvfb-run` gives it one |
| `ui.*` missing from a benchmark | No screen | Run it where there is one |
| A key chosen in Help > Keys... doesn't work, or the menus show the wrong key | Kalibre's key differs from JUCE's | App test "ui (0197, layer 2): every key is written and read as JUCE's..." prints any that differ |
| A plug-in's panel in the rack is blank in Kalibre's own window | Its JUCE part was told an older place (0x0, hidden) after a newer one, telling it having laid the window out again | `Window::placeHosted` goes round again (16 December); tests "window (UAT 16 December)..." and app test "UAT 16 December: in Kalibre's own main window a plug-in's window in the rack is drawn..." |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/draw/`, `Tests/App/References/resizing/`, `Tests/App/References/transform/`, `Tests/App/References/tree/`, `Tests/App/References/ui/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The theme's look: a menu's item and header sizes, its border and gap | app test "stage 6 (0199, layer 7, piece 6, step 11): the theme's own look gives a menu's sizes as JUCE's LookAndFeel_V4 gave them…" (both measurers) | `getIdealPopupMenuItemSizeWithOptions` and the rest | the same, but for a fallback font's letters in words shrunk to fit a small item (a combo box's list under 20 pixels): JUCE shrinks every font to one height, Kalibre's fonts are in points, so the fallback's is the main font's points (a difference kept) |
| A tip laid out: its lines, their places, its window's size | app test "…the theme's own look lays a tip out as JUCE's TextLayout laid it out…" (14 tips, blank and spaced lines too) | `createLayoutWithBalancedLineLengths`, `getTooltipBounds` | the same |
| A question's fonts and colours; the tree's, the text box's and a slider's box's colours | app test "…the theme's own look gives a question's fonts and colours…" (every palette) | `getAlertWindow*Font`, `findColour` | the same |
| The screens: each one's areas, pixels, scale, dots per inch, the main one, its notch; a screen for 4,000 points and rectangles; the pointer; in front | app test "stage 6 (0199, layer 7, piece 6, step 11): Kalibre's own screens are JUCE's Displays…" | passes | passes on the Mac (one screen, 0 apart); Windows and Linux by CI |
| Screens side by side at different densities laid out in points, found for a point, a rectangle and a pixel | app test "…screens side by side at different densities are laid out in points as JUCE's Displays lay them out…" (seven layouts, JUCE's own `updateToLogical` reached in the test) | passes | passes: 0 differences (broken on purpose: 4,661) |
| Every key, written and read as JUCE's, matching as JUCE's | app test "ui (0197, layer 2): every key is written and read as JUCE's KeyPress writes and reads it" | passes | passes: 2,324 keys (every named key, letter, digit and sign, with seven sets of modifiers), none different |
| The keys the musician chose, kept and read back | app test "ui (0197, layer 2): the keys the musician chose are kept in Keys.json as JUCE kept them" | passes | passes: byte for byte |
| Keys run their commands; one given to another command is taken from the first | app tests "window: a key can be given to another command...", "keys: Home and End...", "tools: " | passes | passes |
| A view placed, drawn, clicked, given keys, named and pressed by a screen reader | app test "ui (0197, layer 2): a Kalibre view carried by JUCE..." | passes | passes |
| The notation editor: drawn, clicked to add, choose and remove notes, its playhead | app tests "otation" (4), "message line: a message gives way..."; KalibreRender's 6-notation, 20-auto-cc-notation, 23-starting-blocks-notation | passes | passes: the pictures pixel for pixel as before |
| The piano roll: every tool, the mouse rules (0009), keys, the CC lanes drawn and drawn in, the lane under the notes, scrolling to notes moved | app tests "iano roll" (12), "tools: " (11), "auto cc: ", "articulation manager: ", "UAT 9 December: the piano roll scrolls...", "draw (0196" (8); KalibreRender's piano-roll pictures | passes | passes: with JUCE drawing everything (`KALIBRE_SOFTWARE_DRAWING=on`) every picture as before; on the card, notes' corners smoothed a little differently (0196 allows it) |
| The Keys panel, the video, the offline effects | app tests "keys: ", "a key can be given", "lower zone" (7), "window: " (13) | passes | passes |
| The lower zone, holding its editors, the mixer and the meters as its own children | app tests "lower zone" (7), "editor bar" (UAT), "piano roll" (12), "notation" (3), "mixer" (3), "meters: ", "sample editor", "video", "drums: " (11), "window: " (13) | passes | passes |
| A view inside another drawn on the graphics card (`setDrawnOnCard`) | app test "draw (0197, layer 2): a view inside another, marked heavy, is drawn on the graphics card..." | a carrier's switch | the view's own; its carrier follows |
| The device rack's modulators and their shape picture, drawn on with the mouse | app tests "modulator" (8), "rack: " (4), "device rack" (2), "plug-in panels", "plug-in slots", "match loudness", "x/y morph" (2), "last touched" (2); KalibreRender's "21c-modulators" | the picture | the same, byte for byte |
| The track headers (their buttons and name JUCE's inside them) | app tests "keep loaded: ", "frozen tracks: ", "track headers: ", "track names: ", "arrangement" (11), "UAT 9 December: a track waiting...", "folder" (16); KalibreRender's every arrangement, "55-arm-four-ways" | the pictures | the same, byte for byte |
| The Plug-in Manager, the Keys window, File > Export... and Import..., Split at Transients' question | app tests "export: " (7), "import: File > Import...", "split at transients: " (2), "window: the keys are under Help..."; KalibreRender's "15-plugin-manager", "38-export-window", "38-import-window" (the Plug-in Manager's own test, "plug-ins: every list to choose...", is CI's: it isn't run on the musician's Mac) | the pictures | the same, byte for byte |
| The devices' own panels: the Stereo Split's scope, the Multiband's spectrum, X/Y Morph's pad, Drum Pads' overview, the instruments' knobs, the Container's rows, the parts' columns, a JSFX's sliders | app tests "stereo split: " (3), "multiband: " (3), "x/y morph: " (2), "drum pads: " (9), "sampler: " (9), "synth: ", "built-in instruments: ...", "container: " (8), "jsfx: " (2), "family devices: a JSFX's sliders...", "...a Drawer's window...", "themes: " (7); KalibreRender's device pictures | the pictures | the same, byte for byte |
| The browser and its Sounds tab (the frame, the tabs, the chosen sound's strip) | app tests "browser: " (7), "sounds: " (14, not the one through the audio device), "presets" (3), "pictures: " (4), "sampler: " (9); KalibreRender's browser and sounds pictures | the pictures | the same, but for the scan's progress line where it was caught |
| The top bar (its readouts too) and the transport bar | app tests "top bar" (6), "transport" (3), "message line" (4), "timer" (7), "battle pass" (6), "song version" (2), "tempo" (15), "scale" (4), "Load Again" (2), "ui (0197" (5); KalibreRender's every picture, the top and bottom bands | the bars | the same, pixel for pixel, but for the running clock |
| The drum grid, the step sequencer, the Euclidean editor, their swing and gate | app tests "drums: " (11), "steps: " (2), "euclidean: ", "random: " (12), "swing and gate" (2), "drum pads: " (9), "pattern" (5); KalibreRender's "3-drums", "4-steps", "5-euclidean", "42-kalibre-drums", "50-drum-pads" | the pictures | the same, byte for byte |
| A menu opens beside the view that asked (`componentOf`) | app test "ui (0197, layer 2): a view's carrier is found from the view..." (failed first: it found none, so the piano roll's, the CC lanes' and the Cue strip's menus opened at the pointer) | beside it | beside it |
| The mixer: its strips, the loudness panel, thousands of tracks | app tests "mixer" (3: the master's strip beside the loudness, thousands of tracks), "meters: playing", "cue"; KalibreRender's "7-mixer", "16-mixer-versions-and-cue" | the pictures | the same, byte for byte |
| A view's tooltip | the mixer's Cue strip (`View::setTooltip`, shown by its carrier) | `SettableTooltipClient` | the same tip |
| The Studio window, the Articulation Manager | app tests "articulation manager: " (2), "window: " (13), "agents: Kalibre listens..."; KalibreRender's "10-studio", "24-articulation-manager", "24b-articulation-folders" | the pictures | the same, byte for byte |
| A view hears of another theme (`View::themeChanged`) | app test "ui (0197, layer 2): a view and the views inside it hear of another theme..."; "themes: " (7) | `lookAndFeelChanged` | passes |
| A view's own look, for it and what it holds, the nearest one up (`View::setLook`, `lookFor`) | core test "ui (0199, layer 4): a view's own look draws it and what it holds..." | `setLookAndFeel`, `getLookAndFeel` | passes (a broken lookup fails it in 8 places) |
| A view knows when it's on screen (`isShowing`) | core test "ui (0197, layer 2): a view is showing when..." | `Component::isShowing` | passes |
| A view knows the screen's pixels a point where it's shown (`pixelScale`: 2 on a Retina screen, 1 where it isn't shown) | core test "window (0197, layer 2): a view knows the screen's pixels a point..." | the peer's `getPlatformScaleFactor`, the display's `scale` | passes |
| The sample editor, Library Folders | app tests "draw (0197, layer 2): the sample editor..." (a drag chooses its range; waveform and spectrum on the card as JUCE draws them), "Library Folders takes..." | no test (the sample editor) | passes |
| A view's pointer, help, frames and italic words | core test "ui (0197, layer 2): a view's pointer, its help, its frames..." | n/a | passes |
| The Meters tab drawn | app tests "draw (0196" (pixel for pixel through a kept list; on the card within the edges' smoothing) | passes | passes |
| A screen reader finds every control and can say its name | app test "ui (0197, layer 1)" | 74 controls in the demo song's window (the browser on Plug-ins, the lower zone on Devices), 72 named (the arrangement's two scroll bars aren't) | passes with the Meters tab Kalibre's (it says "Meters" as before) |
| A menu holds what JUCE's does: words, numbers, greyed, ticked, keys, colours, headings, separators, submenus (an empty one greyed) | core test "ui (0197, layer 3): a menu keeps JUCE's rules..."; app test "ui (0197, layer 3): a menu of Kalibre's own, shown by JUCE, holds what the same calls on JUCE's PopupMenu hold..." | `PopupMenu` | the same, item for item; the Mac's own menu reads back the same |
| A menu shown, let go of, answers 0 and does nothing | the same app test | passes | passes |
| The Mac's own menu: opened, chosen in, its item's action done and then the answer given; let go of, 0 | app test "ui (0197, layer 3): the Mac's own menu, chosen in..." (failed first: the answer came before the action) | the order | the same order |
| Every menu in Kalibre (the arrangement's, the rack's, the browser's, the piano roll's, the devices', the menu bar's) | app tests "window: " (13), "plug-in slots", "drums: " (11), "top bar" (6), "iano roll" (12), "articulation" (3), "pictures: " (4), "tools: " (11), "device rack" (2), "rack: " (4), "modulator" (8), "scale" (4), "song version" (2), "sampler: " (9), "x/y morph: " (2), "container: " (8), "clip launcher" (9), "lower zone" (7), "drum pads: " (9), "CC lane", "mixer" (3), "presets" (3); the plug-in menus' "plug-ins: " tests on CI | passes | passes |
| A question holds what JUCE's AlertWindow does, part for part (words, lists, ticks, buttons, greyed, keys), and answers what was typed, chosen and ticked; a panel's own button closes it | core test "ui (0197, layer 3): a question holds its fields and buttons..."; app test "ui (0197, layer 3): a question of Kalibre's own is JUCE's AlertWindow built by the same calls..." | `AlertWindow` | the same, part for part |
| Every question in Kalibre: the export and import windows, Save the changes?, the renames, Track Delay, Tempo, Time Signature, Insert Bars, the export queue, Give To, runs, chords, presets, templates, workspaces, Fix Note Timings, Split at Transients, Link maps, a Lua tool's message | app tests "export: " (7), "import: ", "split at transients: " (2), "window: " (13), "UAT" (60), "UAT 9 December: the export queue" (2), "track presets: ", "fix note timings" (4), "tools: " (11), "sampler: " (9), "drum pads: " (9), "drums: " (11), "lua" (2), "folder" (16), "arrangement" (11), "top bar" (6), "random: " (12), "agents: " (8); KalibreRender's question pictures, with JUCE drawing (`KALIBRE_SOFTWARE_DRAWING=on`) | the pictures | the same, byte for byte |
| A file panel asks the system for what JUCE's `FileChooser` was asked (open, several, a folder, save and its overwrite warning), and a cancel reads as before | app test "ui (0197, layer 3): a file panel of Kalibre's own asks the system for what JUCE's FileChooser was asked..." | `FileChooser`'s flags | the same flags; an empty file when cancelled |
| On Windows the panel is Windows' own dialog, set as JUCE's set it: the options, title, folder, file name, default extension and kinds, for 18 kinds of request | app test "stage 6 (0199, layer 5): on Windows an Open or Save panel…" (JUCE's code, ported line for line, the answer; failed with the default extension from any number of kinds); shown on Windows by hand | `juce_FileChooser_windows.cpp` | the same, its owner Kalibre's window (better) |
| On Linux the panel is zenity or kdialog, chosen and run as JUCE's: the exact program, arguments, folder and window, on 10 kinds of computer; the answer read the same; closed, the program stopped | app test "stage 6 (0199, layer 5): on Linux an Open or Save panel…" (real programs run, `sh` standing in; failed with zenity 4.1.2's rule moved, and with no stop on close); on a Linux desktop by hand | `juce_FileChooser_linux.cpp` | the same; Kalibre's own folder and surroundings untouched (better) |
| A file panel opens on the Mac near the top of the screen, above plug-ins' windows | by hand (a panel can't be driven by a test) | `FilePanelsMac.mm` | the same: still the system's own panel |
| The Mac's panel, made by Kalibre, is set as JUCE's set it (title, message, kinds of file, files or folders, several, aliases, new folders, where it starts, the name, the level), greys other kinds, and Kalibre's windows wait while it's open (0199 layer 5) | app test "stage 6 (0199, layer 5): on the Mac an Open or Save panel is the Mac's own…" | `juce_FileChooser_mac.mm` | the same settings, read back from the panel; by hand in the UAT |
| A combo box's list: on the Mac the Mac's own, placed as an `NSPopUpButton`'s (over the box, the chosen item or the first where the box is, at least as wide), the keys the Mac's; JUCE's list, as wide as the box, on Windows and Linux and with `KALIBRE_JUCE_MENUS=on` (0199 layer 5) | app tests "ui (0197, layer 4): Kalibre's own combo box…" (the list's place and width read on the screen; failed with it below the box), "stage 6 (0199, layer 2): a combo box's list…" | JUCE's `ComboBox` | the same, the Mac's list as the Mac's |
| The Mac's menu bar: Kalibre's menus, made again as each opens, keys written beside them, the items doing what they say, the app menu's Hide and Quit | app test "ui (0197, layer 3): the Mac's own menu bar holds Kalibre's menus..." | JUCE's (no keys written) | passes; keys written |
| A menu opens quickly | `ui.menu` | 10.6 ms | 8.2 ms (Kalibre's menu, shown by JUCE's) |
| A question opens quickly | `ui.question` | 13.6 ms | 12.7 ms (Kalibre's question, asked as JUCE's) |
| A settings window opens quickly | `ui.settingsWindow` | 17.3 ms | not yet |
| Typing shows at once | `ui.type` | 0.08 ms a character | not yet |

The theme's look tests keep JUCE's answers (0199 layer 7, piece 8), in
`Tests/App/References/look/`: the colours for every system, the menus',
tips' and fonts' a file per system (they rest on the system's fonts, by
its own measurer; Windows' and Linux's from CI before the fetch goes);
with JUCE's shaper, which goes with JUCE, they're asked live meanwhile.
They ask a `theme::LookAndFeel` of its own, not `JuceLook`'s base.

The made-up layouts' test keeps JUCE's answers (0199 layer 7, piece 8),
in `Tests/App/References/screens/`: the screens and lookups as lines, the
pixels-to-points as numbers, held within a thousandth as before. This
computer's own screens can't be kept (they're the machine's): that test
asked JUCE while it was here, and now checks Kalibre's answers agree with
each other (one main screen, found at its own middle).

| A button clicks as JUCE's: a click, let go off it, dragged off and back, a right-click of its own, greyed, `triggerClick` a moment later | core test "ui (0197, layer 4): a button clicks as JUCE's..."; app test "ui (0197, layer 4): Kalibre's own button takes clicks, drags off, keys, toggles and radio groups as JUCE's did" (against `HouseButton` as it was, on `TextButton`) | `TextButton` | the same, click for click (JUCE's drags are judged by the screen's real pointer, so those are held to JUCE's rule as its code writes it) |
| A button's keys: Space and Return only when Tab brought the keys, Shift-Return as JUCE's, Escape lets them go | the same app test | `HouseButton` on `TextButton` | the same |
| Toggles and radio groups, by click and by the code, told in JUCE's order | the same app test; the core test | `TextButton` | the same order |
| A screen reader hears a button as JUCE's: role, name, description, help, tick and "On"/"Off", press and toggle; drawn the same off, on, greyed and armed for audio and MIDI | app test "ui (0197, layer 4): a screen reader hears Kalibre's own button as JUCE's, and it's drawn as JUCE's was" | `TextButton` | the same; 0 pixels differ |
| A tick box clicks, takes Return, is greyed, and is told set by the code only when asked, as JUCE's `ToggleButton`; a screen reader hears the same; drawn the same off, on and greyed | app test "ui (0197, layer 4): Kalibre's own tick box clicks, takes Return..."; core test "ui (0197, layer 4): a tick box ticks and unticks..." | `ToggleButton` | the same; 0 pixels differ; the Studio and Export windows' renders identical |
| A wheel over a view that doesn't use it scrolls what holds it | app test "ui (0197, layer 4): a wheel over a view that doesn't use it scrolls..." (failed first: it was lost) | a JUCE `Component` in a `Viewport` | the same |
| A slider is dragged, clicked, Option-clicked, double-clicked, wheeled, keyed, typed into (and Escaped) as JUCE's, told in the same order with the same values: the mixer's fader (skewed, " dB"), a pan knob, a step's swing, a modulator's knob, a JSFX slider | app test "ui (0197, layer 4): Kalibre's own slider is dragged, wheeled, typed into..."; core test "ui (0197, layer 4): a slider maps, snaps, drags..." | `Slider` | the same, value for value |
| A slider is heard by a screen reader as JUCE's: role, name, help, value and its words, range and step; set by it as a gesture | the same app test | `Slider` | the same |
| A slider is drawn as JUCE's in the theme: the fader, knobs, the swing, the boxes' words, greyed | the same app test (each alone on a solid ground); the renders | `Slider` | 0 pixels apart; every render identical |
| Velocity drags (Ctrl, Option or Command held) | not held to JUCE's in a test: JUCE's moves the real pointer | `Slider` | the same code, line for line |
| A combo box is set from code (at once, a moment later, not told), keyed, wheeled, clicked, chosen from its menu (and Escaped), greyed and cleared as JUCE's, told in the same order: the Studio's timecode, a MIDI port list (a separator, a heading, an item that can't be chosen), a JSFX list | app test "ui (0197, layer 4): Kalibre's own combo box is clicked, chosen from..." | `ComboBox` | the same, message for message |
| A combo box is heard as JUCE's: role, name, help, its choice read only, open or shut, press and show menu | the same app test | `ComboBox` | the same |
| A combo box is drawn as JUCE's in the theme: chosen, words not an item's, nothing chosen, holding the keys, greyed | the same app test (each alone on a solid ground); the renders | `ComboBox` | 0 pixels apart; every render identical |
| A label is drawn as JUCE's: the articulations' "Delay (ms):", an instrument knob's name squeezed to fit, a JSFX setting's name, a JSFX's load error over several lines; greyed; its words changed | app test "ui (0197, layer 4): Kalibre's own label draws its words..." (each alone on a solid ground) | `Label` | 0 pixels apart |
| A label is heard as JUCE's: its words as its name and value, its tip | the same app test | `Label` | the same |
| A scroll view is set, wheeled (up, down, sideways, Shift, Option, Command, tiny), keyed (arrows, pages, Home, End, with Shift, a letter), its thumb dragged, its track clicked and held, its content shrunk and grown, the view grown, its steps and bars' thickness changed, as JUCE's, told the same: a tall editor, a wide strip, both ways | app test "ui (0197, layer 4): Kalibre's own scroll view and scroll bars..." | `Viewport`, `ScrollBar` | the same, message for message |
| A scroll bar is drawn and heard as JUCE's in the theme | the same app test (each alone on a solid ground); the renders | `ScrollBar` | 0 pixels apart; every render identical |
| A scroll bar held beside its thumb pages at once, again after 400 ms, every 40 ms, until let go; a dragged thumb moves by its share | core test "ui (0197, layer 4): a scroll bar held beside its thumb..." | `ScrollBar` | as JUCE's code |
| A list is chosen from as JUCE's: rows set, keys (arrows, pages, Home, End, Shift, Return, Delete, Backspace, Command-A, a letter) one and several at a time, clicks (plain, Command, Shift, right-click on chosen and not, a double-click, chosen on letting go, toggling clicks), drags (its model asked for the same rows), the wheel, rows trimmed and grown, taller rows, an outline, scrolled to a row and half way, where a point is | app test "ui (0197, layer 4): Kalibre's own list is chosen from..." | `ListBox` | the same, message for message |
| A list is heard as JUCE's: a table of its rows, each named, its tip, chosen, one or several, focus, press and toggle, its place; a screen reader's focus, toggle and press | the same app test | `ListBox` | the same |
| A list is drawn as JUCE's in the theme: its rows (the model's), chosen, scrolled, its bar, its outline | the same app test (each alone on a solid ground); the renders (the browser's plug-ins, patches and sounds, the Plug-in Manager) | `ListBox` | 0 pixels apart; every render identical |
| A text box is typed into (letters, what may not be typed, too many), keyed (Home, End, words with Option and Shift, Backspace and Delete, a word back, at the start and the end), undone and redone, all chosen, Return and Escape, clicked, Shift-clicked, dragged, double- and triple-clicked, clicked past the end, typed into by the system (an accent held, words composed then chosen), set told and not: a search box, the delay box (right, restricted), a narrow port box (scrolled), told the same, the caret in the same place | app test "ui (0197, layer 5): Kalibre's own text box is typed into, keyed, clicked, undone and typed into by the system as JUCE's TextEditor..."; core tests "ui (0197, layer 5): a text box..." (2) | `TextEditor` | the same, message for message, the caret to the pixel |
| A text box is drawn as JUCE's in the theme: empty with its hint, typed, a word chosen, all chosen, scrolled, right-justified | the same app test (each alone on a solid ground); the renders (the browser's, the Plug-in Manager's and the Articulation Manager's search boxes, the Studio's ports) | `TextEditor` | 0 pixels apart; every render identical |
| Letters from another font (Japanese, Chinese) | the same app test: the same words, caret and choice | squeezed to its font's old height (its `withDefaultMetrics`), so 家 drew smaller than the letters beside it | drawn at their own size, as everywhere else Kalibre draws words; the caret a little taller beside them |
| A text box is heard as JUCE's: an editable text box (a read-only one as words), its name, its tip, its words, its caret, its choice set | the same app test | `TextEditor` | the same |
| A slider's value typed into, a track's name typed into: Return keeps it, Escape doesn't, a click elsewhere keeps it, told only if it changed | app tests "ui (0197, layer 4): Kalibre's own slider..." (typed into, Escaped), "track names: double-click opens the name to type..." | `Label`'s editor | Kalibre's own text box, the same |
| A character typed shows at once | `ui.type`, `ui.typeOwn` (Release, the musician's Mac) | 0.102 ms | 0.078 ms |
| A window of Kalibre's own sends the mouse where JUCE's does: enter, exit, moves (and a move before a press somewhere new), presses kept by their view, drags, clicks counted (single, double, triple, held long), clicks let through, the wheel passed on | app test "ui (0197, layer 6): a window of Kalibre's own sends the mouse where JUCE's sends it, event for event..." (JUCE's own `MouseInputSource` through a stand-in for the system's window, no window shown); core test "window (0197, layer 6): the mouse goes where JUCE sends it..." | `ComponentPeer::handleMouseEvent` | the same, event for event (50 events) |
| The keys in a window of Kalibre's own: on a click, to the parents, Tab's order, away from what's greyed, hidden or gone | core test "window (0197, layer 6): the keys go where JUCE sends them..." (JUCE's rules from its code: `grabKeyboardFocusInternal`, `FocusHelpers`, `handleKeyPress`) | JUCE's | the same rules |
| A window of Kalibre's own draws its views as JUCE draws a tree: each in place, clipped, the hidden not, only the part asked; a part drawn again in the window's places | core test "window (0197, layer 6): drawn as JUCE draws a component's tree..." | `Component::paintEntireComponent` | the same order and clips |
| A label's box typed into, in a window of Kalibre's own: over it, its words chosen, Return, Escape, a click elsewhere | core test "window (0197, layer 6): a label typed into shows its box over it..." | `Label`'s editor | the same |
| The Mac's own window takes the Mac's events to the views: clicks (with Shift), drags, right-clicks, the wheel's size, keys typed by the system, the arrows, Command-A before the menu bar, Japanese composed and set, the caret's place for the system | app test "ui (0197, layer 6): a window of Kalibre's own on the Mac takes the Mac's mouse, wheel, keys and typing..." (AppKit's own events, the window never shown) | JUCE's NSView peer | passes |
| Windows' own window takes Windows' messages to the views: clicks (with Shift), drags, right-clicks, the wheel's size (60/256 a notch), characters typed, the arrows, Ctrl-A; what it keeps is Windows' own drawing; its tip's window | app tests "ui (0197, layer 6): a window of Kalibre's own on Windows ...", "... the tip in a window of Kalibre's own on Windows ..." (SendMessage, the window never shown) | JUCE's HWND peer | checked by CI's Windows |
| Linux's own window takes X11's events to the views: clicks (with Shift), drags, right-clicks, the wheel's size (50/256 a notch), keys typed, the arrows, Ctrl-A; what it keeps is Linux's own drawing; its tip's window | app tests "ui (0197, layer 6): a window of Kalibre's own on Linux ...", "... the tip in a window of Kalibre's own on Linux ..." (XSendEvent under xvfb, the window never shown) | JUCE's X11 peer | checked by CI's Linux |
| Windows' own window composes typing with the input method: what's composed typed over what's chosen and underlined, the caret where the system says, what's settled on put in its place, typing going on after it | app test "ui (0197, layer 6): a window of Kalibre's own on Windows takes Windows' mouse, wheel, keys and typing..." (Japanese, the IME's steps told directly) | JUCE's HWND peer's `handleImeComposition` | checked by CI's Windows |
| Windows' screen reader finds the same controls, in the same order, saying the same: control types, names, descriptions, help, greyed, ticks, values, ranges, a text box's words, rows chosen, what each can do; and invoking, stepping, choosing words and choosing a row do the same | app test "ui (0197, layer 6): Windows' screen reader finds a window of Kalibre's own as it found JUCE's..." (JUCE's own UI Automation providers and Kalibre's, side by side) | JUCE's `AccessibilityNativeHandle` and its UIA providers | checked by CI's Windows |
| A screen reader moves through a text box's words as JUCE's did: by letter, word, line and the whole, from every place, each way, with and without the spaces after a word | app test "ui (0197, layer 6): a screen reader moves through a text box's words as JUCE's did..." (`kf::ui::heard::textBoundary` against JUCE's `AccessibilityTextHelpers::findTextBoundary`) | JUCE's own, called | 2592 places, 0 apart |
| Full screen and back on Windows and Linux, as JUCE's peers did it; menus shown beside the view, on the screen, by the app's own | app tests "ui (0197, layer 6): a window of Kalibre's own on Windows goes full screen and back...", "... on Linux goes full screen and back..." | JUCE's peers' `setFullScreen` | checked by CI |
| Files dragged in on Windows and Linux go to the view that takes them: entered, left past it, entered again, dropped; a file not taken refused | app tests "ui (0197, layer 6): files dragged from Explorer onto a window of Kalibre's own on Windows ..." (OLE's `IDropTarget` told directly), "... from a file manager onto a window of Kalibre's own on Linux ..." (a source window on a connection of its own, XDND step for step) | JUCE's peers | checked by CI |
| The Mac's own window draws its views as the Mac's own drawing does | the same app test | n/a | 0 pixels apart (within the display's colour matching) |
| The tip shows as JUCE's TooltipWindow showed it: after 600 ms at rest, not where pressed, gone on a press, the wheel or leaving, the next at once | core test "window (0197, layer 6): the tip shows as JUCE's TooltipWindow showed it..." | JUCE's TooltipWindow::timerCallback, read | passes |
| The tip on the Mac: beside the pointer where JUCE put it, the same size, drawn as the theme's | app test "ui (0197, layer 6): the tip in a window of Kalibre's own on the Mac..." | JUCE's TooltipWindow, the theme's drawTooltip | same size and place; 0.9% of pixels far apart (the words' edges) |
| A drag within a window: entered, moved, left, dropped, to the first interested target up from the pointer, after the source | app test "ui (0197, layer 6): a drag in a window of Kalibre's own is told to the views as JUCE's DragAndDropContainer told them, event for event" | JUCE's DragAndDropContainer, side by side | 37 events identical |
| Escape ends a drag; the target told it left; nothing dropped | core test "window (0197, layer 6): a drag within the window goes where JUCE's DragAndDropContainer takes it..." | JUCE's DragImageComponent::keyPressed, read | passes |
| Files from the system: the first interested view up from the pointer, entered, moved, left, the drop a moment later | core test "window (0197, layer 6): files dragged in from the system..."; app test "ui (0197, layer 6): files dragged from the Finder onto a window of Kalibre's own on the Mac..." | JUCE's ComponentPeer::handleDragMove and its Mac peer, read | passes |
| The Mac's screen reader finds the same controls, in the same order, saying the same: roles, titles, labels, help, values, greyed, what each can do, a list's rows and the chosen one; and pressing, stepping, typing and choosing a row do the same | app test "ui (0197, layer 6): the Mac's screen reader finds a window of Kalibre's own as it found JUCE's..." | JUCE's AccessibilityHandler and its Mac elements, side by side | 24 controls identical, before and after |
| A question's window is laid out as JUCE's AlertWindow: its size, every field, label and button in the same place | app test "ui (0197, layer 6): a question's window of Kalibre's own is laid out as JUCE's AlertWindow was, part for part" (four questions: fields, title only, one box, a panel with words, lines and ticks) | `AlertWindow::updateLayout` | identical, to the pixel |
| A key held and let go: to the view with the keys, then its parents; held whatever a letter's case, with just its modifiers; forgotten when the window gives up the keys | core test "window (0199, layer 4): a key held and let go is told to the view with the keys…" | `ComponentPeer::handleKeyUpOrDown`, `KeyPress::isCurrentlyDown`, read | passes; Instant Virtual Instrument's keyboard on it takes JUCE's 33 keys, plays JUCE's notes |
| A question's keys: a button's own key, Escape with none, Return with one button, other keys passed on; drawn the same | app test "ui (0197, layer 6): a question's window of Kalibre's own answers Return, Escape and its buttons' keys as JUCE's AlertWindow did..." (each key sent to both) | `AlertWindow::keyPressed`, `drawAlertBox` | 9 keys answered the same; 0 pixels apart (fields), 32 of 162,900 (more words: a line breaks a pixel apart) |
| A question's first box ready, its words chosen, typing replaces them and no key reaches the shortcuts (the UAT, 0133) | app test "ui (0197, layer 6): a question's window of Kalibre's own has its field ready..." | `ui::present` with JUCE's | passes |
| A view's transform: what's under the pointer, points each way, areas, the part drawn again, a native child's place, what's told, the pixels | app test "stage 6 (0199, layer 7, piece 6): a view's transform is JUCE's…" (six transforms, a part in a part, by halves, three quarters and fractions) | `Component::setTransform` | the same; 25 of 60,000 pixels a shade apart at the edges, none further. Broken on purpose six ways (finding, drawing, drawing again, telling, the whole place in the parent, the cut) and seen to fail |
| A view told its parents changed: added, taken out, moved to another parent, its parent added or taken out, kept on top, in the same order | app test "stage 6 (0199, layer 7, piece 6): a view is told its parents changed as JUCE's parentHierarchyChanged tells it…" | `Component::parentHierarchyChanged` | 22 tellings identical (it failed first: setAlwaysOnTop's telling) |
| A native child in a view shrunk and cut: told the part that shows and its scale before its place, again when either changes, scrolled out told nothing shows | app test "stage 6 (0199, layer 7, piece 6): a native child in a view that's shrunk and cut is told the part of it that shows…" | JUCE's `PluginClip` (0058), what it cut and scaled | passes |
| On the Mac, a plug-in's view in a view shrunk and cut: drawn shrunk, only where it shows, clicked there at its own point, never stretched; hidden with what holds it | app test "stage 6 (0199, layer 7, piece 6): a plug-in's view on the Mac in a view that's shrunk and cut…" (a red stand-in that stretches with what holds it) | JUCE's `PluginClipMac` (`KalibrePluginClipView`) | passes; broken on purpose (no cut, no clipping) and seen to fail |
| A bare window: JUCE's with no flags on Windows (styles) and Linux (type, state, Motif's hints); the helper's own panel on the Mac | app tests "stage 6 (0199, layer 7, piece 6): a bare window of Kalibre's own on …" | JUCE's peer, side by side (the Mac's: the panel the helper made) | Windows and Linux checked by CI |
| A button draws quickly | the same rig, 2,000 draws (Debug) | 29 µs | 31 µs |

The window tests of each system keep JUCE's answers (0199 layer 7, piece 8,
step c): `Tests/App/References/mac-window/` (the tip's size and picture,
drawn at twice the size whatever the screen's, what VoiceOver hears, the
style of JUCE's resizable window, which a plain window of that style stands
in for when it's kept to the screen), and `windows-window/` and
`linux-window/` (what Windows' screen reader hears; a bare window's
styles, and on Linux its hints by name, since an X server numbers them its
own way), recorded on CI's machines.
On the Mac, broken on purpose (each control's help with a "!" after it):
all 48 lines heard differ, and it fails.

## Measures

`ui.*` on the musician's Mac (Release, 13 December, before layer 2): a
menu 10.6 ms, a question 13.6 ms, a settings window 17.3 ms, a character
typed 0.08 ms. JUCE's window side in Kalibre's own code: 2,024 uses in 115
files (views 1,348, menus and questions 342, controls 258, text 16,
windows 60), of which 57 in the bridge (`DrawJuce`), kept until layer 6:
1,967 to move. After layer 2's first step (Keys and the Meters tab): 1,935;
with the notation editor: 1,932. With every menu Kalibre's own (layer 3's first
step): 1,496 (menus and questions 342 → 145), and 194 in the bridges; with
every question Kalibre's own: 1,300 (menus and questions 106), 221 in the
bridges. Then (Release, the musician's Mac): a menu 8.2 ms, a question 12.7 ms.
With every file panel Kalibre's own: 1,219 (menus and questions 25), 224 in
the bridges. With the Mac's own menu bar: 1,218 (menus and questions 24: the
menu bar on Windows and Linux, Lua's waiting menu, JUCE's look for what JUCE
still draws, all layer 6's). With every button Kalibre's own (layer 4's
first step): 1,182 (views 842, controls 240), 229 in the bridges. The count
never saw `HouseButton` (222 uses in 39 files), which was JUCE's
`TextButton` underneath until now. With every tick box Kalibre's own: 1,175
(controls 231). With every slider and knob Kalibre's own: 1,132 (controls
185), 249 in the bridges (a slider's box typed into is JUCE's `Label` there
until layer 5). With every list Kalibre's own: see the 0197 record. With
every box typed into Kalibre's own (layer 5): text 23 uses in 2 files
(`Theme.*`: JUCE's `TextEditor` colour ids the look reads, and the
question window's own fields, which went with it in layer 6); a character
typed 0.078 ms, JUCE's 0.102 ms. With the question window Kalibre's own
(layer 6), JUCE's `AlertWindow` is used only by the parity tests
(`uikf::toJuce` of a question) and the theme's colours for it.

## History

- 20 December 2026 (Build 907): `Window::activeWindow()` only a window
  its system said has the keys, one at a time, and shown.
- 19 December 2026 (0199 layer 7, piece 6, step 11): the carriers'
  `nativePlace`, `drawNow`, `lookChanged` and `keyToWindow`;
  `Window::notePressElsewhere`; JUCE's half of `editors::`
  in `EditorsJuce.h`.
- 19 December 2026 (0199 layer 7, piece 6, step 11):
  `Window::activeWindow()` and `Window::screenArea()` (JUCE's
  `getActiveTopLevelWindow`, for Kalibre's own windows); `MainView` in
  files of its own, `MainComponent` the tests' and tools' carrier;
  `SettingsWindow` on Kalibre's rectangles.
- 19 December 2026 (0199 layer 7, piece 6, step 11):
  `Window::pressesSoFar`, a plug-in apart's window raised on every press
  in Kalibre's own windows, from a test that failed first.
- 19 December 2026 (0199 layer 7, piece 6, step 11): the system's
  clipboard Kalibre's own (`systemClipboard`); the keys held asked of
  JUCE only when a view JUCE carries told of them last.
- 19 December 2026 (0199 layer 7, piece 6, step 11): the theme's
  controls without JUCE's notifications, colour ids, `SparseSet`, `var`,
  `KeyPress` and `onScreen`; `Theme.h` includes no JUCE.
- 19 December 2026 (0199 layer 7, piece 6, step 11): `UiJuce` split:
  `Uikf.h` (Kalibre's half, no JUCE) and `UiJuce.h` (JUCE's, for the
  tests and tools), told apart through `uikf::carriers()`;
  `uikf::JuceChildren` became `uikf::Children`, `Event::mods` Kalibre's
  `Modifiers`, the menus' places and the questions' bounds Kalibre's
  rectangles.

- 19 December 2026 (0199 layer 7, piece 6, step 11): the theme's look
  (`theme::LookAndFeel`) JUCE-free: its menu sizes, question fonts, tips
  and colours its own; the JUCE half moved to `theme::JuceLook`.

- 20 December 2026 (0199 layer 7, piece 8, step c): the window tests of
  the Mac, Windows and Linux on JUCE's answers kept.

- 20 December 2026 (0199 layer 7, piece 8, step c): a list's spare rows
  past its end left out of what a screen reader hears (`Window::isHeard`),
  as JUCE's row marked itself ignored; VoiceOver had heard an empty list
  item for each. Found by the screen reader's test moved onto Kalibre's
  own window (`Tests/App/MainHeld.h`): 99 controls, 25 of them empty rows
  of the empty plug-in list; now 74, 72 named, JUCE's count.

- 19 December 2026 (0199 layer 7, piece 6, step 11): `kf::ui::screens`,
  `pointerNow`, `buttonsHeldNow`, `inFront` (Screens.h, ScreensMac.mm),
  in place of JUCE's `Desktop` for the main window's first place, the
  settings windows', the toolbox's, Battle Pass, IVI's window, the drawn
  menus and the questions.

- 18 December 2026 (0199 layer 7, piece 6, step 5b): a plug-in's own window
  cut and shrunk by Kalibre's window (`Hosted::cutTo`, `Window::shownOf`;
  `NativeChild` on each system: the Mac's clipping view with scaled bounds,
  Windows' region, Linux's X shape), and JUCE's `parentHierarchyChanged`
  for every view. The rack holds a device's window in a view of its own,
  shrunk by a transform: no JUCE clip, no carrier; a plug-in apart's helper
  is told the part that shows and its scale from the same. Questions hide
  the devices' windows in Kalibre's own views. Found by the hook's test:
  JUCE tells a view when it's kept on top or not.
- 18 December 2026 (0199 layer 7, piece 6, step 5a): a view's transform
  (`View::setTransform`, `draw::Transform`: JUCE's `setTransform`, scaled
  and moved, as Kalibre uses it), for the rack to shrink a device's window
  to fit: drawn through it (`draw::Transformed`), found under the pointer,
  its points and area in the window, drawn again and a native child in it
  placed through it, and told as a move that wasn't one; held to JUCE's
  (`Tests/App/TestTransform.cpp`: six transforms, a grid of points every
  3.5, every part's points, area and redrawn part, what's told, the
  pixels). As JUCE's, what a shrunk view holds isn't cut at its edge (JUCE
  draws it there though it can't be clicked: cutting it once more shaded
  the edges fainter than JUCE's), and its cut is the whole pixels around
  it. Found by the same test: the window rounded a point half way between
  two away from 0 (-0.5 to -1) to find what's under the pointer; JUCE's
  rounds a half to the even one (-0.5 to 0), as Kalibre's does now
  (`kf::roundToInt`): a point at a view's very edge found its parent.
- 18 December 2026 (0199 layer 7, piece 6, step 4b): a button's edges shared
  with one beside it (`Button::setConnectedEdges`, JUCE's flags; Kalibre's
  look draws them round as before), and the look's tree (`Look::treeIndent`,
  `treeColours`, `drawTreeOpenButton`, LookAndFeel_V3's and V4's) for
  Kalibre's own tree ([tree-view.md](tree-view.md)). A panel JUCE carries
  (`editors::Carrier`, the tests') goes when its panel's deleted by another
  (a plug-in's own window closed with it, 0056), as JUCE's component did
  when it was the panel; from "own LV2 (0199, layer 4): the plug-in deleted
  with its window open…", which failed when the panel became a view.
- 18 December 2026 (0199 layer 7, piece 6, step 4): every view can be kept
  on top of its brothers and sisters (`View::setAlwaysOnTop`, JUCE's rule:
  one added later goes behind it) and watched as it moves, resizes and goes
  (`View::Watcher`, JUCE's `ComponentListener`: told it's going while it's
  still in its parent); the diagonal resize pointer
  (`Cursor::Kind::bottomRightCornerResize`); size limits and the resize
  corner ([resizing.md](resizing.md)). Each proved against JUCE's
  (`Tests/App/TestResizing.cpp`). A device's window is a view of Kalibre's
  own now (`kal::DevicePanel`); where JUCE still carries one (the rack's
  clip, a plug-in apart's helper, the tests), a JUCE part inside it takes
  its place and showing as soon as it's carried (it waited to be moved:
  the generic list of controls was empty, from its test).
- 14 December 2026: a view's own look (`View::setLook`, `kf::ui::lookFor`,
  JUCE's `setLookAndFeel`), for Instant Virtual Instrument's window, which
  keeps the original's colours and Text Size inside Kalibre (0199 layer 4).
  A core test; a lookup that ignores a view's own look fails it.
- 14 December 2026: `kf::ui::NativeChild`, a plug-in's own window's home
  (0199 layer 4): a window of Kalibre's own holds a plug-in Kalibre hosts
  itself straight (`kal::PluginWindow`), no JUCE part between; elsewhere
  its JUCE editor puts it in its own peer. Proved by "own hosting (0199,
  layer 4): a plug-in's own window is a view the system embeds…" (failed
  first) and "clap hosting (0199, layer 4): the test CLAP's window…".
- 14 December 2026: the settings windows' test counts only pixels more than
  8 of 255 apart from JUCE's (the letters' smoothing differs on Linux by up
  to 7), with the musician's OK; a question's box gets the keys on Linux
  before the X server has put its window on screen.
- 14 December 2026, from CI (every build had failed since layer 7): a
  window of Kalibre's own on the Mac is kept to the screen by the Mac's own
  rule always, as JUCE's `constrainFrameRect` asks it; 734b36c had kept it
  only while resized by hand, wrongly reading JUCE's. CI's older macOS
  shrinks a tall window whose title bar starts above the screen (it did
  JUCE's settings windows), this Mac's newer one doesn't, so the test asks
  both windows directly: "window (0199, from CI's Mac): a window of
  Kalibre's own is kept to the screen by the Mac's own rule, as JUCE's
  is…" (`TestOwnWindowMac.mm`), failing first. Battle Pass's layer 7 test,
  brand new, now expects the size JUCE's window has on that screen, not
  920 x 780 on any screen. The question window asked for a Mac-only
  setting (`minimisable`) that Windows' window hasn't: Windows' build
  broke; and the Linux pop-up's `takeKeys` was hidden by `show`'s argument
  of the same name (now `focusPopup`): Linux's build broke.
- 15 December 2026: on the Mac a combo box's list is the Mac's own menu
  (`uikf::showMacList`, `MenusMac.mm`), placed as a real `NSPopUpButton`
  places its menu (measured beside one: with nothing chosen it still puts
  its first item over the box, not the list below it). A test's wait for a
  menu that was let go of before it opened no longer answers the next one
  (`answerMacMenuWhenOpen` drops itself on `dismissMacMenus`). Two tests
  changed with the musician's OK: "a combo box's list…" now asks for the
  Mac's own (JUCE's with `KALIBRE_JUCE_MENUS=on`), and the combo box's
  test reads its box after Return once JUCE's list is up, before JUCE's
  shuts itself (the tests' app isn't in front). Not yet: the list's left
  edge is the box's, where a pop-up button's is 12 points left, to line up
  its words (AppKit's inset isn't told).
- 14 December 2026, from CI: on Linux a pop-up (the toolbox) closed before
  the X server had it on screen asked for the keys anyway, was refused
  (BadMatch) and Xlib ended the program. It now takes them only while
  it's on screen, and a refusal is caught (`takeKeys`,
  `WindowLinux.cpp`). Caught by the toolbox's tests on CI's Linux.
- 14 December 2026: the Mac's Open and Save panels made by Kalibre (stage
  6, 0199 layer 5, `OwnFilePanelsMac.mm`), JUCE's with
  `KALIBRE_JUCE_FILE_PANELS=on`; and a combo box's list stays JUCE's,
  shaped like the box now in Kalibre's own windows too (`uikf::showList`),
  as the Mac's own menu doesn't yet match a list: the combo box's parity
  test caught it once the Mac's menus were the default. Tests first:
  "stage 6 (0199, layer 5): on the Mac an Open or Save panel…", "stage 6
  (0199, layer 2): a combo box's list…".
- 14 December 2026: a question over Kalibre's own main window is asked in
  a window of Kalibre's own, not JUCE's (stage 6, 0199 layer 5):
  `Window::addModal`, `removeModal`, `modal` (the pop-up one of them);
  `ui::ownQuestionPlace`, `ui::pluginsAside`. Tests first: core "window
  (0199, layer 5): a window that waits for an answer (a question) takes
  all the input while it's open…", app "stage 6 (0199, layer 5): a
  question over Kalibre's own main window is asked in a window of
  Kalibre's own…"; the layer 7 main window test finds the question's
  window either way (API move).
- 14 December 2026: the Mac's own menus by default (stage 6, 0199 layer
  2), JUCE's with `KALIBRE_JUCE_MENUS=on`; the test program holds them
  open (`uikf::holdMenusForTests`, `menuOpen`, `dismissMenus`,
  `chooseInHeldMenu`). App test first: "stage 6 (0199, layer 2): on the
  Mac a menu Kalibre opens is the Mac's own by default…"; two tests that
  waited for JUCE's open menu moved onto `menuOpen` (API move).
- 14 December 2026: layer 7, from CI: a window of Kalibre's own is placed
  and sized where it's asked, larger than the screen too, as JUCE's
  (`constrainFrameRect` on the Mac kept but while resized by hand; on
  Windows no greatest size, and the smallest only while resized by hand;
  on Linux the new size at once, not when the server answers);
  `SettingsWindow::centreAroundComponent` and `centreWithSize` as JUCE's
  (kept 12 points inside the screen only when centred on a window). The
  0115 window test checks its own window is deleted, not every one.
- 14 December 2026: layer 7: the toolbox in a pop-up window of Kalibre's
  own (`Window::setPopup`, `Options::popup` on the Mac, Windows and Linux),
  JUCE's small modal window only with `KALIBRE_JUCE_WINDOWS=on`. Core test
  first (a press and the wheel elsewhere close it, a key elsewhere is its,
  giving up the keys closes it), then the app's (the toolbox over the main
  window, Esc in the main window closing it, a click on the browser's bar
  only closing it). Stage 5b's layers all done.
- 14 December 2026: layer 7: the main window is Kalibre's own
  (`kal::MainWindow`), and the browser with it; JUCE's behind
  `KALIBRE_JUCE_WINDOWS=on`. Questions over it in a small window of their
  own (`ui::setHostView`), the rack's swipes found in either window
  (`SwipeArea`), the settings windows centred on it, menus beside their
  buttons. App tests, failing first: the window, its title, a key with
  nothing focused, a question over it while it waits, and a plug-in
  dragged with the mouse from the browser's list onto the rack in it.
- 14 December 2026: layer 7: what the main window needs of Kalibre's own
  window: a view's window and place on the screen (`Window::holding`,
  `screenAreaOf`; `uikf::screenArea`, so a menu shows beside its button in
  any window), the gate (`Window::setGate`: while JUCE has something modal
  open, a press, the wheel and keys in Kalibre's own windows go to it, as
  in JUCE's; a click on a settings window closes the toolbox), the input
  watch (`setInputWatch`: the top bar's timer counts Kalibre's own
  windows) and a drag of a drawn picture (`Peer::startDragOf`: the
  arrangement's clip chip, no longer JUCE's `DragAndDropContainer`
  itself). Three core tests and an app test, failing first.
- 14 December 2026: layer 2 done: the main window's frame is Kalibre's own
  view (`MainView`), carried by `MainComponent` (JUCE's, a
  `DragAndDropContainer`) until layer 7 (an app test, failing first; the
  tests reach the view with `->`, API moves). Every view Kalibre draws is
  now its own: what's left of layer 2's count is the plug-ins' own windows
  and their pictures, JSFX's and the Lua tools' graphics and the theme's
  LookAndFeel (until stage 6), and the window's own parts layer 7 takes
  (the clip drag, the activity watch, the menu bar on Windows and Linux).
  JUCE's window side: 662 uses.
- 14 December 2026: layer 2: the toolbox's box is Kalibre's own view, in
  JUCE's small window until layer 7 (an app test, failing first). Found by
  its pictures: `Pen::pathOf` joined a path's next piece onto a closed
  curve before it (JUCE's flattener doesn't call a closed curve's last line
  "last in its sub-path"), drawing a stroke across the scissors; now a piece
  starts with each sub-path's first line (a test, failing first). JUCE's
  window side: 682 uses.
- 14 December 2026: Linux: `LinuxWindow::isVisible` is what was asked (shown
  until hidden), as JUCE's and the Mac's and Windows' own, not the X
  server's MapNotify a moment later (`onScreen` still says that): Build 794's
  Keys, Studio and Battle Pass tests found their windows hidden. Layer 2:
  the device rack, its panels and modulators are Kalibre's own views (a
  test, failing first; the rack's 30 tests moved onto `uikf::Carried`); a
  panel hands drops to the plug-in's window; the clip that shows it is a
  `uikf::Foreign`. Layer 7, found on the way: since the plug-ins' windows
  became Kalibre's own, a question no longer stepped them aside (the test,
  looking for JUCE's window, had failed since); now `PluginWindow::all`.
  JUCE's window side: 695 uses.
- 14 December 2026: layer 7: a window of Kalibre's own holds JUCE's parts
  (`kf::ui::Hosted`, `uikf::Foreign` put in its native view by JUCE's own
  embedding, following its view, hidden with it, gone with it: a core test
  and an app test, each failing first). Layer 5: an editable label is a text
  box to a screen reader, pressed to open its box, as JUCE's (the window's
  count back to 77 controls, JUCE's 74; a core test, failing first).
  Then the plug-ins' own windows in windows of Kalibre's own
  (`kal::PluginWindow`: the rack's ⧉, X/Y Morph's corners, Split's parts;
  tests failing first, the rack's window tests moved onto it). Then the
  picture taker's (in front: `Options::inFront` on each system, a test
  each, failing first; the picture test reads the plug-in's colours from
  Kalibre's window on the screen).
- 14 December 2026: layer 7: DAW Battle Pass's window is a `SettingsWindow`,
  the script's ImGui view in it (`ToolProcessor::createView`), Esc left to
  the game (`setClosedByEscape`); an app test, failing first.
- 14 December 2026: layer 2: the Lua tools' windows, ImGui's (Midi Catalogue)
  and gfx's (Orchestration Helper), are Kalibre's own views; ImGui's frame is
  drawn on Kalibre's own canvas (`drawImGui`: its shapes as paths, its
  letters cut from the font's atlas once each, in their colour). A view knows
  the screen's pixels a point where it shows (`View::pixelScale`, asked of
  its `Peer`: a window's system, the Mac's `backingScaleFactor`, Windows'
  and Linux's own scale, JUCE's peer). JUCE's window side: 726 uses.
- 14 December 2026: layer 2: the Clip Launcher's grid, the Drum Machine's
  pad rows and Drum Pads' tiles are Kalibre's own views, taking drops as
  `DropTarget` and `FileDropTarget`, in the device's `AudioProcessorEditor`.
  JUCE's window side: 791 uses.
- 14 December 2026: layer 2: the arrangement (`Arrange`, the tracks along
  time) is Kalibre's own view, carried in the main window by a
  `uikf::Carried<Arrange>`; its headers are its own children, its playhead
  each refresh of the screen (`onEachFrame`), its drawing over its children
  on the card too (`JuceView`'s `cardOver`). A view that takes drops
  (`kf::ui::DropTarget`, `FileDropTarget`) is carried by a `DropCarrier`,
  which hands JUCE's drags and the system's files to it (a test). JUCE's
  window side: 817 uses.
- 13 December 2026: layer 7 begun: the settings windows (Studio, Keys, the
  Plug-in Manager, Library Folders, the Articulation Manager) are windows
  of Kalibre's own (`kal::SettingsWindow`), JUCE's behind
  `KALIBRE_JUCE_WINDOWS=on`; each drawn as JUCE's window drew it, to the
  pixel, its title, its smallest size (`Options::smallest` on each
  system's window, JUCE's `setResizeLimits`), closed with its close button,
  Command-W or Esc; drawn again when the theme or the text size changes,
  which JUCE's weren't.
- 13 December 2026: layer 2 goes on: `kf::draw::Justify` has the rest of
  JUCE's names (the same numbers as JUCE's `Justification`), and every
  placing of words in Kalibre's own code uses it (191 of JUCE's gone, the
  guide's pictures unchanged); `kf::ui::modifiersNow` in place of JUCE's
  `ModifierKeys::currentModifiers` (JUCE's asked while its windows carry
  the views, else what Kalibre's own window was last told); keys read in
  Kalibre's own codes where views had turned them back into JUCE's;
  `Controller::chooseTrack` and `chooseClip` take `kf::ui::Modifiers`.
- 13 December 2026: Windows' screen reader through UI Automation
  (`kf::ui::WindowsAccess`), compared with JUCE's providers side by side;
  `kf::ui::heard`, the rules every system's screen reader shares, with
  JUCE's text boundaries ported and proved place for place.
- 13 December 2026: layer 6 on Windows and Linux: their menus shown by
  the app's (`setMenuShower`, as the Mac's), full screen as JUCE's peers,
  input methods (IMM32 on Windows, composed in place; XIM on Linux, which
  JUCE's had not), and Linux's window in points, by the screen's scale as
  JUCE worked it out; `TextBox::underlined` for tests.
- 13 December 2026: layer 4 begun: `kf::ui::Button` and `kf::ui::Look`;
  `HouseButton` made one, so every button in Kalibre is Kalibre's own,
  drawn by the theme as JUCE's was; `View::setEnabled`, `focusCause`,
  `tickState`; `uikf::ButtonAttachment` for a device's on/off setting;
  `uikf::viewIn` for tests to find Kalibre's own among JUCE's children;
  then `kf::ui::TickBox`, the Studio window's ticks and the Export and
  Import windows' buttons and ticks Kalibre's own; then `kf::ui::Slider` and
  `kf::ui::ValueRange`, every slider and knob in Kalibre made one (the
  mixer, the rack's modulators, the step and Euclid editors, the drum
  machines, the built-in instruments, Container, the splitters, Hardware
  Insert, JSFX sliders, Split at Transients' sensitivity), and
  `uikf::SliderAttachment`; and the wheel over a view that doesn't use it
  passed on to what holds it (lost since layer 2); then `kf::ui::ComboBox`,
  the Studio settings' seven lists and JSFX devices' lists made one; then
  `kf::ui::Label`, the instruments' knob names, JSFX settings' names and
  load errors, and the articulations' delay made one.

- 13 December 2026: layer 6 begun: `kf::ui::Window`, a window's half
  that's the same on every system, held to JUCE's mouse rules event for
  event; then the Mac's half, `kf::ui::MacWindow`, and the Mac's own
  drawing, `kf::draw::MacCanvas`. And the carrier's `hitTest` follows
  JUCE's for a view that lets clicks through (a track's name had caught
  them since layer 5). Then the tip, drag and drop, and VoiceOver in the
  window; then Kalibre's own question window, `kf::ui::QuestionView`,
  asking every question in Kalibre in place of JUCE's `AlertWindow`.
  Then Windows' and Linux's halves, `kf::ui::WindowsWindow` and
  `kf::ui::LinuxWindow`, with their own drawing.
- 13 December 2026: layer 5: `kf::ui::TextBox` (JUCE's `TextEditor`'s
  rules for a line), `kf::ui::TextInput` (the system's typing and a screen
  reader through the carrier), `kf::ui::clipboard()`, `kf::draw::Measurer`
  (JUCE's shaper lays a line out); the search boxes, the Articulation
  Manager's delay and the Studio's ports made one; a slider's value and a
  track's name typed into one (`Peer::startTyping`), `kf::ui::Label`
  editable; `MenuShape::atPointer` for a text box's menu.
- 13 December 2026: begun (0197, layer 1): counted and measured.
- 13 December 2026: layer 3 begun: `kf::ui::Menu`, every menu in Kalibre
  made one (the menu bar's built as one and handed to JUCE's), shown by
  JUCE's `PopupMenu` or, with `KALIBRE_OWN_MENUS=on`, the Mac's own; then
  `kf::ui::Question`, every question in Kalibre made one, asked inside the
  window as JUCE's `AlertWindow`; then `kf::ui::FilePanel`, every file panel
  one, kept by what asks (`uikf::FilePanels`) and still the system's own;
  then the Mac's own menu bar, with `KALIBRE_OWN_MENUS=on`.
- 13 December 2026: layer 2 begun: `kf::ui` (keys, mouse, views), the JUCE
  bridge (`UiJuce`), and the first to move: the keys and the Meters tab; then
  the notation editor, its JUCE buttons and CC lanes inside it as `Foreign`;
  then the CC lanes, the piano roll, the Keys panel, the video and the
  offline effects; `JuceChildren`, `uikf::Event`, pointers, `onEachFrame`;
  then the sample editor and Library Folders; the Studio window and the
  Articulation Manager, and `View::isShowing`; the mixer, its strips and
  the loudness panel, and `View::setTooltip`; the pattern editors; and
  `componentOf` mended (it never found a view's carrier); the top bar, its
  readouts and the transport bar; the lower zone, `View::setDrawnOnCard`
  (the carrier's `drawOnCard` gone), the device rack's modulators, the
  browser and its Sounds tab; the track headers, the Plug-in Manager, the
  Keys window's holder, the Export, Import and Split at Transients
  questions' panels, the devices' own panels, and `View::themeChanged`.
- 14 December 2026 (0199, layer 4): a key let go, `keyStateChanged` and
  `isHeldNow`, on every system and through JUCE's windows; Instant Virtual
  Instrument's keyboard plays from the computer's letter keys on it.
- 16 December 2026 (UAT): `Window::placeHosted` safe when telling a hosted
  view lays the window out again: every plug-in's panel in the rack was
  blank in Kalibre's own window. `uikf::Foreign` follows its part's own
  place and showing (the browser's Audio tab drawn over its buttons), and
  `WindowSystem::pointerHere` hides a tip the pointer's left for another
  window (tips left on screen over the Save panel).
  `kf::ui::NativeChild` on the Mac tells `onFirstPlaced` once it's in a
  window, not on first being put in a view (the rack's plug-ins, never
  attached, black).
- 21 December 2026 (0201): the screens written again for Kalibre: laying
  screens of different densities side by side is a `Layout` of its own
  (each screen beside the one it touches, then the ones beside those), and
  the Mac's screens read by `screenOf`; the notes without JUCE. Every
  layout and lookup is as it was: the two screen tests pass unchanged.
- 21 December 2026 (0201): the system clipboard written again for Kalibre:
  on Windows the clipboard held open by `Opened` and the words' memory made
  by `wordsIn`; the Mac's and Linux's notes without JUCE. The same words
  each way: the clipboard tests pass unchanged.
- 21 December 2026 (0201): `Heard.h` written again for Kalibre: a word's
  boundary found by one function for either direction (`wordAlong`), a
  line's start going back by walking to the line feed before it, the notes
  saying what each answer is without JUCE. The screen reader tests (a text
  box's words from every place, the list, the button, the scroll view) pass
  unchanged.
- 21 December 2026 (0201, step 9): the button, tick box, value range and
  slider written again for Kalibre: a click counted in one place, the
  slider's layout by its box's side, its wrap-or-stop sums one function
  (`keptAlong`), its decimal places and key step each a function of their
  own, the notes saying what each rule is without JUCE. The button, tick
  box, slider, wheel and parameter tests pass unchanged.
- 21 December 2026 (0201, step 9): the combo box, label, scroll bar and
  scroll view written again: a combo box's entries by their kind (an item,
  a separator, a heading) and its words' place one function; the label
  heard by one rule; the scroll bar's part seen kept inside its range by
  one function (`keptInside`); which of a scroll view's bars show worked
  out by `barsFor`. Their tests pass unchanged.
- 21 December 2026 (0201, step 9): the list written again: its row views a
  ring (row r always shown by the view at r mod their count), the keys'
  moves one table, a row's choice told by one function; the plain look's
  notes reworded. Its tests, the drawn Open and Save panel's and the
  browser's pass unchanged.
- 21 December 2026 (0201, step 9): the text box written again: where its
  line starts one function (`textOrigin`), its keys' functions one of their
  own (`keyFunction`), moving by words by the kind of character, its menu a
  list, its notes in its own words. Its tests pass unchanged.
- 21 December 2026 (0201, step 9): the question window written again: its
  fields made by small functions, the two scrolled lists by one
  (`scrolled`), the layout in named stages (the words, the size, the
  buttons, the fields), the balanced wrap's evenness its own function. Its
  tests pass unchanged.
- 21 December 2026 (0201, step 9): the tree written again: its private
  parts by Kalibre's own names (`RowView`, `Rows`, `Scroller`), the root's
  reopening one function, the choice's moves and the keys written plainly
  (the keys a table), its notes in its own words. Its tests pass unchanged.
- 21 December 2026 (0201, step 9): the theme's look (`Source/App/Theme.cpp`)
  written again: a menu item's size and font fitted by one helper, every
  note saying what's drawn in its own words, the app's control template
  `AppControl` (it was `JuceNamed`). Its tests pass unchanged.
- 21 December 2026 (0201, step 9): Instant Virtual Instrument's keyboard
  written again: where each key sits a small table of the white key it is
  or sits before, the key under a point found black first, the pointer's
  and the typing keys' notes each in one function; the window's notes in
  its own words. Its tests pass unchanged.
- 21 December 2026 (0201, step 9): the window (`Window.cpp`) written again:
  what watches the pointer told by one call that says whether the window is
  still there, a click's count and a press becoming a drag each a function
  of their own, Tab's order and a screen reader's one walk by place; its
  private parts by Kalibre's own names, its notes in its own words. Its
  tests pass unchanged. That ends step 9: every view written again.
- 21 December 2026 (0201, step 10): Instant Virtual Instrument's tie from
  a control to its setting written again (shown at once on the message
  thread, set only when it's another value, a drag one gesture); its
  processor's notes and its settings store's say what they do in their own
  words. Its tests pass unchanged, its settings saved to the byte.
- 23 December 2026 (0214): scrolling sideways over a control goes to what holds it when that can move
  sideways (`Viewport::canScrollAcross`), and never turns the control; on the Mac a window paints only the
  parts that asked to be, each by itself, not the box round them all.
- 23 December 2026 (0216): `TextBox::setMultiLine`, a box of many lines, for the Notepad device; the box of one line as it was.
