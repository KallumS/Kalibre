# 0206. Automation costs what it changes

Status: accepted (22 December). Follows [0202](0202-silent-plug-ins-rest.md),
[0203](0203-the-engines-own-work.md) and [0204](0204-tracks-played-ahead.md);
amends 0089's pieces of sixteen samples.

## Context

A song of 128 tracks with six lanes and two LFOs each cost twice what the same
song did without them. Since 0089 an automated plug-in was called every sixteen
samples of a block whatever its lanes did, so each lands on its sample: eight
calls for a block of 128, with nothing changed in most of them. And the engine
worked out again, for every sample of every track, things that are the same for
the whole block.

## Decision

- **A plug-in is called afresh only where a value changes.** The places looked
  at are the same as before (every sixteen samples and at every point), so a
  change lands on the same sample; a place where every lane is as it was last
  given cuts nothing. A plug-in apart's helper is told the same cuts.
- What a plug-in was last given is compared with what's next, not what it was
  *nearly* given: steps too small to give (under 1e-7) add up until they're
  given, or a slow fade would never arrive.
- **The song's place at each sample is worked out for a block at once**
  (`TempoMap::ticksAlong`): which tempo it's in is looked up once. Across a
  tempo change or on a ramp, each sample's own, as before.
- **A lane is read stretch by stretch** (`edit::LaneReader`): the two points
  it's between, and the bend between them, once each, not once a sample.
- **No points in the block, nothing looked for**, as in nearly every block.

## Numbers

The musician's Mac (M1), 128 tracks of Kalibre Synth, 128 samples, flat out
(`KalibreBench --automation`), of what the time allows:

| | Plain | Automated |
| --- | --- | --- |
| Before (tracks ahead as 0204 first had it) | 16 to 17% | 31 to 35% |
| After | 11 to 12% | 22 to 25% |

(The Mac wasn't idle; the figures wander by two or three points.) In the test
song, 3,211 calls to a plug-in where there were 12,136. In a profile, which
the rest of the Mac doesn't disturb, the engine's work is 0.52 of the
synth's own, from 0.62 before the last two of these.

Automated still costs twice what plain does, and will: **over half of all the
time is Kalibre Synth making its sound**, whose filter is worked out sample by
sample while it moves. That's how it sounds, so it's left.

## How it's proved

Each the same to the last bit: "automation: a plug-in is called afresh only
where a lane's value changes, and sounds the same to the bit as in pieces of
sixteen"; "resting (0202): a plug-in whose lane has moved..."; the core's
"tempo: the ticks of a run of samples..." (12,000 runs over tempo maps made by
chance) and "automation: a lane read place after place..." (600,000 places);
and "plug-ins apart: a whole song with heavy automation and modulation nulls
against JUCE's way", which caught the slow fade above.
