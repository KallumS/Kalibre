# 0186. A plug-in's window is closed where it is; uninstalled plug-ins leave the list

## Context

Two reports from the musician on Build 471 (10 December):

1. **A crash** closing Kontakt 8's window of its own: the crash report has
   Kalibre docking it (`DeviceRack::dock`, from the window's close button),
   JUCE deleting its VST3 window, and Kontakt crashing as it tore down its
   own editor (`NI::NGL::SubFormControl::onDestroy`, inside its Libraries
   browser).
2. **Plug-ins deleted from the Mac stay in Kalibre**: in the browser, the
   menus and the Plug-in Manager.

The first: a window closing (0056, 0115) took the plug-in's view out of the
window first (`clearContentComponent`), then deleted it. Taken out of the
window, JUCE takes the view out of the Mac's window too
(`removeFromSuperview`), so when the plug-in was told it was going
(VST3's `IPlugView::removed`) and let go of its editor, the view it had been
put in was already off the screen. VST3 asks hosts the other way round: the
view it was attached to stays until `removed()`. The window was also hidden
before. Most plug-ins don't mind; Kontakt 8, tearing down its browser, did.

The second: the list of plug-ins (Application Support/Kalibre) was only ever
added to. A scan replaces what it finds and adds what's new, and nothing
looked for what had gone; nothing looked at all until the musician clicked
Scan for New Plug-ins.

## Decision

- **Every window showing a plug-in's window** (a plug-in on its own, an X/Y
  Morph corner's, a Multiband or Split part's, the one Take Pictures opens,
  DAW Battle Pass's) empties itself through one `editors::empty`: its size
  rules let go of, then the plug-in's window closed **while it's still in
  its window and on the screen**, then the window emptied; only then is it
  hidden, and deleted seconds later as before (0115). Quitting with a
  plug-in's window open closes it the same way.
- **Uninstalled plug-ins are forgotten** (`PluginManager::forgetUninstalled`)
  as Kalibre opens and as every scan starts: any whose format says it's no
  longer there (a VST3 or CLAP file gone, an Audio Unit macOS no longer
  has), listed or turned off (crashed or by hand). Kalibre says which in the
  message line ("Taken off the plug-in list, as they're no longer
  installed: …"), and a scan's summary too.
- **A plug-in on a drive that isn't connected** (`/Volumes/<drive>` on the
  Mac, a drive letter or share on Windows, `/media/<user>/<drive>` on Linux)
  is kept: it's away, not uninstalled.
- What was learned about a forgotten plug-in (what it sends, filed by hand)
  is kept, so reinstalled it's as it was after Scan for New Plug-ins.

## Consequences

Tested: a plug-in's window docked, and the rack closing with one open, is
deleted still inside its window (on the screen where there is one), the
window then hidden and empty (`TestTrackKinds`); plug-ins uninstalled are
forgotten as Kalibre opens and as a scan starts, turned off ones too, saved
so, a scan saying which, and one on a drive not connected kept
(`TestPlugins`). The crash itself is inside Kontakt and can't be run in CI:
whether this ends it is for the musician to try (float Kontakt 8, open its
Libraries browser, close the window). A project using an uninstalled plug-in
says it can't load it, as before.
