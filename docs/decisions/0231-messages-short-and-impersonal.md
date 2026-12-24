# 0231. Messages short and impersonal

Status: accepted (24 December).

## Context

The musician found Kalibre's messages casual, and asked for every one to be impersonal and concise without losing its meaning, by Apple's Human Interface Guidelines: "Save project?" for "Would you like to save the project?".

## Decision

Every message, question, tip and empty list was read, and some 410 written again. The rule from here on:

- **What happened, then what to do.** "Not enough room to save. Choose another place." No apology, no exclamation, no "we", no "sorry", no asides.
- **A question is a few words**, its buttons say what they do ("Save", "Don't Save", "Cancel"), and the line under it says what's lost.
- **Nothing chatty**: "can't be read", not "Kalibre couldn't make sense of it"; "No clips", not "There's nothing here yet".
- **Kalibre isn't the subject** unless something else could be meant.
- **What's needed stays**: names, numbers, menu paths, and why.
- A tip says what the control does, in one sentence where one is enough.

Title Case on buttons and menus, an ellipsis when more is asked, and "click" stay as they were.

## Consequences

- Tests check what a message says in a few places; none had to change.
- The device scripts' own words are in their own repositories, and weren't part of this.
