# Part name (`kf::name`)

<!-- Copy this page for every part of the framework. Keep every heading,
     even when the answer is "none": an empty answer is still an answer.
     Plain words first; code names in backticks after. -->

**In one sentence:** what this part does for the musician.

**Status:** Kalibre's own / half-way (JUCE does …) / JUCE's, being replaced.
**Code:** `Source/Framework/…` · **Tests:** `Tests/…` · **Decision:** 0NNN

## What it does

What the part is for, what uses it, and what it replaced, in a few
paragraphs a musician could follow.

## How to use it

The calls, with a short example of each. What each returns when something
goes wrong.

## Threads

Which threads may call what. Anything that may be called on the audio
thread says so, and says that it doesn't allocate, lock or wait.

## Each system

What differs on the Mac, Windows and Linux, and why.

## Switches and settings

Environment variables, settings, or build options that change how it
behaves, and how to flip back to JUCE's way while both exist.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A symptom, in the musician's words | The cause | How to confirm it and fix it |

Where it writes to the log or the message line, and what a crash report
from inside it looks like (the function names to look for).

## Measures

The benchmark's measures that cover it, what they were before (JUCE's) and
after (Kalibre's own), on which machine and build.

## History

- Date, build: what changed and why (decision numbers).
