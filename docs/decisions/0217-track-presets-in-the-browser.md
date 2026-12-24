# 0217. Track presets by a right-click, and in the browser

Status: accepted (23 December), to try on the Mac. Adds to 0162.

## Context

Track presets have been there since 9 December (0162), only in the File menu. The musician, asking whether Kalibre had them,
looked for them on the track's right-click and in the browser.

## Decision

- **Right-click a track > Save as a Track Preset…** keeps that track; if it's one of several chosen, all of them. The same
  question as the File menu's, asking first before one with that name is replaced (it was replaced without a word).
- **The browser's Presets tab lists them**, marked "Track Preset", under the presets of the chosen track's plug-ins. They're there
  whatever's chosen, and in a new, empty song. Double-click adds the tracks after the chosen one; right-click: Load, Show in Finder, Delete….
  They're in its search and on its map (0213), in a galaxy of their own.
- **The File menu's stays**, and lists the same files.

Not a tab of their own: five names already fill the browser's strip.

## What it costs

Nothing new in the files: those saved before are listed too.
