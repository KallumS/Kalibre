# 0222. Random names for new tracks

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for an option in the Track menu for tracks to be added with randomly made names of two words, off by default.

## Decision

**Track > Random Names for New Tracks**, off until turned on, and kept between songs (`Editing.json`). A track added with no name of its own is "Velvet Harbour" or "Quiet Comet" where it was "Track 5".
93 first words and 102 second ones, Kalibre's own (`Source/Core/TrackNames.cpp`): 9,486 names, never one the song has already.

Folders, returns, summing, FX, Clip Launcher and Cue tracks keep the names that say what they are; a track made from something with a name (an instrument, a sound, an import) keeps that.
