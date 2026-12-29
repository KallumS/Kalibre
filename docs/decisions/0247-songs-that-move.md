# 0247. Songs that move, and what saving and loading got wrong

Status: accepted (29 December), to try on the Mac.

## Context

The musician asked for a full UAT of saving, autosaving and loading once 0246 was done
([`docs/uat/2026-12-29-saving/`](../uat/2026-12-29-saving/README.md)). It found nine faults, none of them from 0246. Each fix but the
fifth (the app's start, tried by hand) began with a test that failed (`Tests/App/TestKeepingSafe.cpp`, "kept safe (0247): …").

## Decision

- **A song's folder can be moved, or copied to another computer.** Audio that's missing where the song says is looked for in the song's own folder as it opens, without a word. Recordings are
  kept there by their whole path, so moving the folder lost them all.
- **Collect All Files and Save writes the paths of audio already beside the song from its folder on**, as it did for what it copies.
- **Collecting two different sounds of one name keeps both.** They were taken for the same if they were as long as each other, and one played in the other's place. They're compared
  byte for byte now.
- **The song's other version (0103) has files too.** Collect, Archive, Relink, Save As and a moved folder only saw the version playing, so the other lost its audio.
- **A song stays that song if its file is deleted or moved while it's open.** It became "Untitled" and its collected audio went missing. Save puts it back; if its folder has gone, it asks where, with the song's name.
- **A song that isn't there says so.** It said the file was empty.
- **After a crash, the autosave is offered when a song is opened from the Finder too**, not only from the Start Screen.
- **A template made with the music finds its audio**, when the song's files had been collected. One made without it left the other version's music in: that's gone. **One of the same name isn't replaced without asking**.

## Consequences

- Audio of the same name in the song's folder is taken for what's missing. Only what's missing is looked for, so a song whose audio is where it says is never changed.
- An agent's `save_template` still replaces one of the same name, as it's asked by name.
