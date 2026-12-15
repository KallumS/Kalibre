/*
    AudioFiles - the one format Kalibre keeps audio in (decision 0079):
    32-bit floating-point WAV, for everything it writes for itself
    (recordings, captures, freezes, bounces, offline effects, sample edits)
    and for audio brought in (an MP3, a FLAC, a 16-bit WAV is copied into the
    song's Audio folder as one). Nothing is lost to rounding inside Kalibre,
    and a level over 0 dB isn't clipped. Exports are as the user chooses.
*/

#pragma once

#include "AudioFormats.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace kal::audiofile
{

// Every sound file Kalibre reads comes through here (decision 0195, layer
// 6): Kalibre's own reader (kf::audio::Reader::openAny, chosen as JUCE's
// AudioFormatManager chooses), or, with KALIBRE_JUCE_AUDIO_FILES=on, JUCE's
// AudioFormatManager itself, inside the same kind of reader. Null if
// neither reads it.
std::unique_ptr<kf::audio::Reader> open (const kf::File&);

// Whether JUCE's readers are in use (KALIBRE_JUCE_AUDIO_FILES=on), read once.
bool usingJuce();

// As JUCE's AudioFormatReader::read into a buffer: a mono file into both
// channels of a stereo buffer, or one side of a stereo file; more channels
// one for one, the last copied into any extra.
bool read (kf::audio::Reader&, juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
           juce::int64 readerStartSample, bool useLeft, bool useRight);

// A file's tags under JUCE's names, for the code that reads them as JUCE's.
juce::StringPairArray metadataOf (const kf::audio::Reader&);

// "*.wav;*.bwf;..." for every kind Kalibre reads, as JUCE's
// AudioFormatManager::getWildcardForAllFormats gives it.
kf::String wildcardForAll();

// A writer for a 32-bit float WAV (the file is replaced, its folder made);
// null if it can't be made. Kalibre's own, or JUCE's with
// KALIBRE_JUCE_AUDIO_FILES=on (decision 0195, layer 6).
std::unique_ptr<kf::audio::Writer> floatWav (const kf::File&, double sampleRate, int channels);

// A writer for an export: "wav", "aiff" or "flac", at 8 to 32 bits (a WAV
// at 32 is float), with the tags JUCE's writers take (WAV only). The file
// is replaced. Null if that kind can't hold it (AIFF at 32 bits, FLAC at
// other than 16 or 24) or it can't be written.
std::unique_ptr<kf::audio::Writer> writer (const kf::String& format, const kf::File&, double sampleRate, int channels, int bits,
                                           const kf::audio::Metadata& tags = {}, bool asFloat = false);
// The same, with the tags as JUCE's writers take them (code that also hands them to JUCE's).
std::unique_ptr<kf::audio::Writer> writer (const kf::String& format, const kf::File&, double sampleRate, int channels, int bits,
                                           const std::unordered_map<juce::String, juce::String>& tags, bool asFloat = false);

// As JUCE's AudioFormatWriter::writeFromAudioSampleBuffer.
bool write (kf::audio::Writer&, const juce::AudioBuffer<float>&, int startSample, int numSamples);

// Whether the file is a 32-bit float WAV already.
bool isFloatWav (const kf::File&);

// Any audio Kalibre can read, written as a 32-bit float WAV at its own rate.
bool convertToFloatWav (const kf::File& source, const kf::File& destination);

} // namespace kal::audiofile
