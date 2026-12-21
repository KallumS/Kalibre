# Channel set (`kf::audio::ChannelSet`)

**In one sentence:** which speakers a plug-in's channels are for (left and
right, 5.1, Atmos, ambisonic), so a surround plug-in is given the layout it
asks for.

**Status:** Kalibre's own, no JUCE (0199 layer 7, piece 5c, step 5, part 4b).
**Code:** `Source/Framework/ChannelSet.*`, `Source/Framework/ChannelSetCoreAudio.h` (Mac)
· **Tests:** `Tests/App/TestChannelSet.cpp` · **Decision:** 0199

## What it does

A plug-in's input or output is a set of channels, and each channel is for a
speaker: left, right, centre, the low-frequency one, the surrounds, the
heights, or an ambisonic channel. The hosts tell plug-ins their layouts this
way: a VST3 by its speaker arrangement, an Audio Unit by Apple's layout tags,
a plug-in apart by the speakers' short names ("L R C Lfe Ls Rs").

It behaves as JUCE's `AudioChannelSet` did (written again for Kalibre, 0201
step 10): each speaker has JUCE's number, a set keeps them as bits, so its channels
always come in the numbers' order (left before right before centre) whatever
order they were added in. On the Mac, `kf::audio::coreaudio` turns Apple's
layouts into sets and back, by a table of Apple's tags that pairs them as JUCE's did; like JUCE's,
it can't keep Apple's order of channels, since a set has none.

It replaced JUCE's in the Audio Unit and VST3 hosts (`AuHost`, `Vst3Host`).
A plug-in apart's helper and the tests' comparisons with JUCE's hosting
still use JUCE's until 0199's piece 8.

## How to use it

```cpp
using kf::audio::ChannelSet;
auto s = ChannelSet::canonicalChannelSet (6);          // 5.1
s.size();                                              // 6
s.getSpeakerArrangementAsString();                     // "L R C Lfe Ls Rs"
ChannelSet::fromAbbreviatedString ("L R") == ChannelSet::stereo();   // true
ChannelSet::discreteChannels (3);                      // three channels of no kind
#if KF_MAC
kf::audio::coreaudio::toCoreAudio (s);                 // kAudioChannelLayoutTag_MPEG_5_1_A
kf::audio::coreaudio::fromCoreAudio (layout);          // a unit's AudioChannelLayout as a set
#endif
```

Unknown abbreviations are left out; a count with no name gives channels of no
kind (`canonicalChannelSet`) or an empty set (`namedChannelSet`), as JUCE's.

## Threads

Any thread. Making or changing a set may allocate (a set of channels past 64
grows), so the hosts settle layouts on the message thread, never in a block.

## Each system

The same everywhere; `ChannelSetCoreAudio.h` is the Mac's alone (Apple's
layout tags).

## Switches and settings

None. There's no way back to JUCE's: both give the same answers.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A surround Audio Unit plays the wrong speakers, or won't load with a layout | The tag Kalibre asked for differs from the one it says it takes | Compare `coreaudio::toCoreAudio` with the unit's `kAudioUnitProperty_SupportedChannelLayoutTags`; the test compares every tag with JUCE's |
| A plug-in apart's sets are named wrongly | Its speakers' short names don't read back | `fromAbbreviatedString (s.getSpeakerArrangementAsString())` should give the set again |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/channels/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every speaker's name, short name, and back from it | "Kalibre's own channel set gives JUCE's answers…" | passes | passes |
| Every named set, every count to 70, ambisonic to the 7th order, their descriptions and order | the same | passes | passes |
| Sets from text (spaces, quotes, numbers, repeats), wave masks, sets built and cut by chance | the same | passes | passes |
| Every Apple layout tag JUCE knows, and layouts by bitmap, by channel and in order; each set's tag | "Kalibre's own Mac speaker layouts give JUCE's answers…" (Mac) | passes | passes |

Both tests keep JUCE's answers (0199 layer 7, piece 8): one scene runs on
either set (they have the same calls), a line of answers a case (2,397 and
621), JUCE's kept as fingerprints in `Tests/App/References/channels/`,
asked live only while JUCE is fetched.

## Measures

None: it's settled when a plug-in's layout is, not while sound plays.

## History

- 17 December 2026, Build 0: ported from JUCE's `AudioChannelSet` and
  `CoreAudioLayouts`, compared with them; the Audio Unit and VST3 hosts use it
  (0199 layer 7, piece 5c, step 5, part 4b).
- 21 December 2026 (0201): `ChannelSet.cpp` written again for Kalibre, its
  named layouts built from their beds and heights in one table, not after
  JUCE's code; the same answers (its tests and the hosting, LV2, LADSPA and
  plug-ins apart tests pass unchanged).
- 21 December 2026 (0201): `ChannelSetCoreAudio.h` written again for
  Kalibre, each tag's speakers in words as Apple's header lists them, not
  after JUCE's code; the same answers (its tests and the Audio Unit tests
  pass unchanged).
