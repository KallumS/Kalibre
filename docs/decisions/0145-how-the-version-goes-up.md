# 0145. How the version goes up

> The numbers here are the **early** 1.0.0 to 1.9.0 of November 2026, not the ones since 24 December ([0234](0234-version-1.md)).

> Replaced on 30 November by [0151](0151-build-numbers.md): Kalibre is numbered by its build.

## Context

29 November: the musician set out how the version should go up, replacing
0136's "the first number for a change to how songs are kept or Kalibre is
used" (which had made Join and the new drags 2.0.0, then 1.4.0 by the
musician's call, 0141).

## Decision

Every change to Kalibre still raises the version (0136), by what it holds:

- **A hot fix** raises the last number: 1.5.3 to **1.5.4**.
- **A few major features** raise the middle number: 1.5.4 to **1.6.0**.
- **An update with five or more major features** raises the first number:
  1.6.0 to **2.0.0**.

A major feature is something new the musician sees or uses (Join, the
plug-in pictures, Kalibre on Linux); a fix, or an improvement to something
there, isn't. When several are made in one session, the version reflects
everything not yet in a release: a sixth feature before the musician makes
a release is still counted with the other five. Docs alone don't raise it.

## Consequences

- CLAUDE.md and docs/CHANGES.md say so; the player follows the same rule
  (its own CLAUDE.md).
