# 0187. Patches kept as plug-ins are; Engine's libraries from its own list; Kontakt's .nki dropped on the window shown

## Context

Three reports from the musician on Build 473 (11 December):

1. **Every new build reads all the patches again**, where the plug-ins are
   just there. The Patches tab (0183) kept nothing: the first time it was
   shown after Kalibre opened, every player's list was read again and the
   drives searched.
2. **macOS asks for permission to look in places**, which is fine, **but
   also for Apple Photos**, which is odd. Engine Player's libraries were
   found by looking two folders down in every folder of the home folder
   (Pictures among them, which holds the Photos library) and on every drive.
   Kalibre is signed ad hoc (no Apple developer certificate), so macOS
   treats each new build as a new app and asks again for every protected
   place it looks in.
3. **A Kontakt patch put on a track opens Kontakt with nothing loaded**, and
   a crash report: Build 473 stopped in `kontakt::HiddenWindow`'s destructor,
   from the loader's timer. The loader opened Kontakt's window out of sight
   and owned its view; the rack, showing the new track, opened Kontakt's
   window too, and as a plug-in has one window at a time (0056) that closed
   the hidden one's view. The loader then dropped the .nki on the rack's
   freshly opened view (a second old, before Kontakt 8 was ready for it), and
   when it finished it deleted the view the rack had already closed. No
   Kontakt state was ever kept on the Mac: no drop had worked.

## Decision

- **Patches are kept** in `Patches.json`, beside the plug-in list: the
  patches, the map files found in the maps folders, what was said, and which
  maps folders they came from. The Patches tab shows them at once; nothing is
  read or searched. **Look Again** reads everything again (and keeps that),
  as Scan for New Plug-ins does; so does choosing other maps folders, and a
  kept list from another Kalibre's kind (`kalibrePatches` is its version).
  `patchmaps::Kept`, `saveKept`, `loadKept` (Core);
  `patchsources::keep`, `loadKept`, `keptFile`; `Browser::showKeptPatches`.
- **Engine's libraries come from its own list**: `contents.json` in
  `~/Library/Preferences/Engine Audio/Engine Player`, each "product" and its
  "location", turned-off ones left out (`patches::engineLibraries`). A
  library in the list on a drive that isn't connected is passed over and
  said so. On the Mac without that list, Engine isn't installed: nothing is
  searched. Elsewhere (untried on Windows) the old search stays, without the
  whole home folder: only Music, Documents and Desktop, and the drives.
- **Kontakt's .nki is dropped on the window that's there**: the rack's, or
  Kontakt's own; only when Kontakt has no window after a second is one opened
  out of sight. Whichever it is, Kontakt's view is given two seconds in it
  before the drop, and the .nki is dropped again when Kontakt's state hasn't
  moved in eight seconds (three drops at most, in the 30 seconds). The
  hidden window watches its view (`SafePointer`) instead of owning it, and
  closes it, in place (0186), only if nobody else has.

## Consequences

- A new build shows the patches found by the last one, with nothing read, so
  macOS has nothing to ask about until Look Again. Patches installed or
  removed since aren't seen until then (as with plug-ins).
- Kalibre no longer looks in Pictures (or Movies, Downloads and the rest of
  the home folder) for Engine's libraries. macOS may still ask about the
  drives, Documents, Desktop or Downloads when Look Again reads, once for
  each new build while Kalibre is signed ad hoc; a Developer ID certificate
  would let macOS remember (not done: it's the musician's to pay for).
- Whether Kontakt 8 takes the dropped .nki is still to be seen on the Mac;
  the message line says what happened, and a load that works is kept, so the
  same .nki then loads at once.
- Tests: `patch maps: the patches and maps found are kept between runs…`,
  `patches: Engine's libraries from its own list…` (Core); `browser: the
  patches found are kept, and shown at once next time…`, `patches: a Kontakt
  patch dropped on the window the rack opens…` (app; on CI, not on the
  musician's Mac, where the app tests touch real files).
