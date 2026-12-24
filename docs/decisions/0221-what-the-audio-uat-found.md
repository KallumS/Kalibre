# 0221. What the audio UAT found

Status: accepted (23 December), to try on the Mac.

## Context

The UAT of the audio and every export ([`docs/uat/2026-12-23-audio/`](../uat/2026-12-23-audio/README.md)) found 22 things. The musician said to fix them all. Each fix began with a
test that failed (`Tests/App/TestAudioUat.cpp`, "audio UAT 23 December: …"); the numbers here are the report's.

## Decision

**MP3s (1, 13).** A loud low tone's one big number filled all 32 bits in the encoder and went round to the other end, as noise. Everything's now a quarter of the size inside, and the
decoder told so in each granule's gain. Levels within 0.002 dB, what's added at most -78.8 dB (it was -2). The file starts with the "Info" frame most encoders put first (Xing's, with LAME's part):
how many samples to leave out at each end, so players start it on time and a loop has no gap; the end isn't cut either. To a loudness target, the MP3 is listened to once made, and made again until
it's that loud, and under -1 dBTP, as it's played. `asShine` still gives shine's own bytes. The test of what an export holds expects the frame, byte for byte (the musician's yes, 24 December).

**Kalibre Sampler (2)** reads a sample as the clips' converter does (`kf::audio::LiveReader`, for a speed that changes as it plays: 90 dB of stopband, a copy of the sample an octave down for each octave up). What's
added is at -98 dB or less; what's too high folds nothing back. At its own key each sample is the file's. Root is a whole key, Tune hundredths, so a dial's rounding doesn't put it a hair out.

**A note on the very edge between two blocks (3)** belongs to one of them, whatever the rounding: each note carries which of the song's changes made it and whether it's been played. 0 of 19,995 are lost (1,230 were, at
unlucky tempos), a song changed while it plays loses none and plays none twice, and a note taken out while it sounds is let go. Each is played on
its very sample, too: rounding put some a sample early, so a frozen track could sit a sample from the live one. The two renders kept from JUCE's graph (`Tests/App/References/graph/busy-song-*.wav`) had one of those, and were recorded
again on 24 December with the musician's yes, once Kalibre with the old rounding was seen to match them to the last bit.

**Freezing and bouncing (4, 5, 6).** Polarity is left out of a frozen file, and turned by the track as before. Bounce in Place takes the track's Volume, Pan, Mute and Send lanes to the new track. Both go on until what rings
has died away (30 seconds at most), and an export with Record the Tail has a frozen track's tail too. An export straight after a freeze or an open waits for the frozen files: the track was silent in it.

**Warping (7, 8, 9).** Granular lines each grain up with the last, and keeps hits where they are and one hit: 0 cents out, -87 dB added. Spectral and Voice stretch, then change the pitch as Repitch does:
0.04 cents. Voice keeps the mouth's shape within 1.8 dB, and its loudness within 0.01. A stretched clip cut in two is the same sound as it was whole.

**Waveforms (10, 11).** A file kept in the song's folder is found from there, and one not there yet is looked for again. They're read afresh when the audio device's rate changes.

**Exports.** AIFF and FLAC hold 24 bits at most, so 32 asked of them is 24 (12), from an older song's queue too, and a file that can't be made leaves nothing behind. **The Mix…** and **Every Track…** ask the bit depth, as
last chosen (14). **Stems That Add Up** plays each track that has a plug-in once, and makes the mix and its own file both from that (15): a synth never plays twice the same, and the difference was in The Rest. Every Track
makes no file for a track with nothing to play, and two tracks of one name are two files: the second took the first's place (18). The song's details go into AIFF (its own chunks, and an ID3 tag) and FLAC (19).

**What's said.** A frozen track's devices say it's frozen (16). The queue says which files their peaks kept quieter than asked, and all of what there is to say is in a window of its own when it's done (17, 22). An export at another rate
than the song's says both (20). Warp Off on a transposed clip says the transposing is kept for when it's warped again (21). A song that can't be read says so in plain words (22).

## Consequences

- **A track frozen before this with Polarity on** plays turned over: unfreeze and freeze it once. The same for a tail that was cut.
- An export of a range in the middle of a song can still cut a frozen track's tail, as nothing says where one of its notes ends and the next begins.
- Stems That Add Up plays a track live, as before, when another's plugged into it: a sidechain, a multi-output instrument's further tracks, a Note Splitter. Those may still leave something in The Rest.
- Kalibre reading an MP3 back leaves its start as it is (Linux and Windows; the Mac's own reader starts it on time).
- 0218's "Not done", the Sampler, is done.
