# 0216. A Notepad, a device to type notes into

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for "a notepad device for Kalibre that will allow users to type out notes and have them reopen in the
device when a project is reloaded", acting like a plug-in.

## Decision

- **Notepad is one of Kalibre's own devices**, under + Add > Kalibre > Audio Effects, on any track. It isn't a VST for
  other DAWs: that would be a program of its own to make and keep up.
- **It does nothing to the sound**, to the bit, and rests always (0202), so it costs nothing to play.
- **Its words are its settings.** So they're kept with the song, and also with a preset of it, a track preset, and a copy of
  its track, with nothing new written for any of those. Typing makes the song Edited.
- **Undo while typing is the page's own**, in steps, as in any box typed into. The song's Undo isn't filled with letters.
- **While the page has the keys they're all its**, Space and Return too. Escape, or a click elsewhere, gives them back to Kalibre.
- **The framework's text box can have many lines** (`kf::ui::TextBox::setMultiLine`): it had one line only, as nothing in
  Kalibre needed more. Words wrap at the box's width; the box of one line works as it did.

## What it costs

A letter typed into a page of 2,000 lines takes about 30 ms in a debug build, as the page is laid out again; a page of
notes is far shorter. One size and weight of letter: no bold, no pictures.

*The test of Kalibre's own list of controls holds each device to JUCE's kept answers. JUCE never saw the Notepad, so its file
(`Tests/App/References/generic/notepad-*.txt`) is a copy of the answer JUCE gave for each of the ten devices with no controls, the same for all ten and on all three systems.*
