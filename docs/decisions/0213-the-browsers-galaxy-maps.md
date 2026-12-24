# 0213. The browser's maps

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for a button in the Plug-ins, Presets, Patches and Sounds tabs that shows what
the tab holds "in a galaxy map window": plug-ins by picture and name, patches by name, sounds by
waveform and name, to move around in two dimensions.

## Decision

- **A Map button** at the end of each of those four tabs' search row, opening a window of its own, one
  for each tab. It starts with the words the browser's looking for, and keeps up with the tab: a scan,
  a favourite, ★ Only, By Type or By Developer, another track's presets.
- **Things that belong together are together.** A cluster is a maker's plug-ins, a library's patches, a
  plug-in's presets, a folder's sounds; a galaxy is instruments, audio effects or MIDI effects, a player,
  or a folder in the folders chosen. (By Developer: a galaxy for each.) Every thing has the same room, in
  staggered rows from its cluster's middle out, in the list's own order; clusters, then galaxies, are packed
  as circles round the biggest (`Source/Core/Galaxy.h`). The same things land in the same places each time.
- **From far off each thing's a star**, in its galaxy's colour (the theme's own, [0215](0215-strong-track-colours.md)); nearer, its name comes in, with its picture or
  its waveform (a letter where a plug-in has no picture). Favourites and what's found are bigger stars; what
  isn't found dims rather than goes, so the map stays the map.
- **Moving about**: drag or scroll to move; pinch, ⌘-scroll, a wheel or − and + to zoom; Fit for all of it.
  A click from far off flies there; nearer, it chooses (a sound plays, with Auto-Play on). A double-click and
  a right-click do what they do in the list, but only for what the first click chose, so a double-click
  from far off can't add a plug-in by accident. The arrows go to what's beside, Return opens, and Return in the
  search box goes to each thing found in turn. A flight's a fifth of a second; with Reduce Motion, none.
- **No dragging out of it** onto a track: `kf` drags within one window. A double-click does it.
- **Made for many**: at most some 4,000 stars are drawn at once (always the same ones), only what's in view is
  named, and pictures are read for a few milliseconds a frame, kept small, and let go when the window's shut.

## Consequences

The map knows nothing of plug-ins or patches: `GalaxyMap::Subject` says what's in it and what a click does, so
another list could have one. The lists' right-click menus are asked for by thing, not by row, so both share them.
Tested in `Tests/TestGalaxy.cpp` and `Tests/App/TestGalaxyMap.cpp`.
