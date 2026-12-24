# 0230. What Kalibre opens with

Status: accepted (24 December).

## Context

The musician asked for a screen when Kalibre opens: a new project, an existing one (the ten last worked on listed), a template (the templates shown), where a new project is saved, and whether there's a newer Kalibre, from the repository's Releases.

## Decision

**The Start Screen** (`StartScreen`): a page over the song, in the main window, not a window of its own (0002). The message line above it stays in sight, so what's said at the start is still read.

- **New Project…** and a click on a template ask where to save first; the project is saved there at once. Cancel changes nothing.
- **Recent Projects**: the last ten saved or opened, newest first, each with its folder. One that's gone isn't listed, and neither are backups, autosaves and templates.
- **Close**, or Esc: the empty, unsaved project Kalibre always opened with.
- **Show at Start** turns it off; **File > Start Screen** shows it again.
- A project opened from the Finder goes straight in.
- **Updates**: the newest release's tag (`build-372`, 0151) is asked of GitHub in the background each time the screen opens. Newer than this build, the screen says so, with **View Release…**. Nothing about the computer or the songs is sent, nothing
  is downloaded, and no answer (no internet, no release yet) says nothing.

## Consequences

- There are no releases yet, so nothing's said until the musician makes one.
- A build made on the computer itself (Build 0) has nothing to compare, and says so.

## Alternatives

- **A window of its own, before the main one**, as most programs have. Rejected: 0002, and the main window is there anyway, loading behind it.
- **Asking about updates once a day.** Rejected for now: one small question at a start is nothing.
