# 0022. Warping

## Context

Loops and recordings should follow the project's tempo.

## Decision

An audio clip can be warped: Repitch (like tape), Granular (50 ms grains; drums and textures) or Spectral (Signalsmith Stretch, MIT; tonal material, and transposing without changing length). The file maps to the timeline through warp markers, or the file's own tempo. A loop named with its tempo ('Drums 96bpm') is warped when imported. The warped audio is rendered on a background thread and played from memory.

## Consequences

Long files take a moment to be ready after a change.

Widened by 0081: a clip whose file runs at the song's tempo throughout is copied, never stretched, in every mode (neutral).

## Amended 21 December 2026

Spectral mode starts Signalsmith Stretch as its README says ("Seeking and
starting"): given the clip's own first `inputLatency()` samples, its input
then running that far ahead of where it plays. Before, it was given the
samples before the clip, so every sound came `inputLatency()` late (2,880
samples at 48 kHz, 60 ms; times the stretch). The app test "engine: a
spectral warp keeps each sound at its moment…" holds clicks to within 2 ms
of where the tempo puts them, stretched and transposed (0.5 ms measured).

*23 December 2026: Repitch reads from the exact place, through 0218's weights; it had asked by whole ticks, and held and jumped.*

*23 December 2026: three more ways, Beats, Voice and Texture, and Spectral the same at every render ([0219](0219-beats-voice-texture.md)).*
