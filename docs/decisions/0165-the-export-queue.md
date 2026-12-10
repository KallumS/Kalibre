# 0165. The export queue, stems that add up, seamless loops

## Context

The orchestral DAW keeps several exports with a project and renders them together,
makes stems that sum to the master, and exports game loops with their tails
folded in.

## Decision

- The song keeps its exports (`Project::exportQueue`): **File > Export
  Queue…** lists them; Add an Export… (name, what, format, bit depth,
  range, loudness, Record the Tail), Take the Last One Out, Export
  Everything… into a folder, each named "<song> - <name>".
- What: the mix; every track (as Export Every Track); **stems that add up
  to the mix**: each track without the master's effects, and one more file,
  The Rest (Master and Shared Effects): the mix less the tracks, so played
  together the files are the mix exactly (32-bit float WAV, all as long;
  64-bit sums, 0081); **a seamless loop of the loop range**: rendered with
  Record the Tail (nothing new plays after its end), what rang on added back
  into its start round and round (`audiotools::foldTail`), loop points in
  the WAV, and the range with its tail beside it for middleware that joins
  them; the MIDI; the notation.
- The orchestral DAW's "true stems" put each stem through the master with its
  side-chains hearing the full mix; Kalibre's engine doesn't side-chain the
  master, so the master's part is a file of its own instead: the sum is
  exact either way.

## Consequences

Tested by cancellation: the files added are the mix within 1e-6
(`TestOrchestra.cpp`), and the loop is the range plus its tail, folded.
