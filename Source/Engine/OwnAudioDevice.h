#pragma once

// Kalibre's own audio devices (decision 0193, layer 6 of stage 2), given to
// JUCE's device manager as more kinds of device, so the rest of Kalibre (the
// engine, Settings' audio page) is unchanged. On the Mac `kf::coreaudio`
// underneath; on Linux `kf::alsa` and `kf::jack`; on Windows `kf::wasapi`. Off unless
// KALIBRE_OWN_DEVICES=on; docs/framework/coreaudio.md, alsa.md, jack.md.

#include <juce_audio_devices/juce_audio_devices.h>

#include <memory>
#include <vector>

namespace kal::owndevices
{

// The name the kind of device goes by in the device manager (and Audio.xml).
inline constexpr const char* typeName = "CoreAudio (Kalibre)";
inline constexpr const char* alsaTypeName = "ALSA (Kalibre)";
inline constexpr const char* jackTypeName = "JACK (Kalibre)";
inline constexpr const char* wasapiTypeName = "Windows Audio (Kalibre)";
inline constexpr const char* wasapiExclusiveTypeName = "Windows Audio (Exclusive Mode) (Kalibre)";
inline constexpr const char* wasapiLowLatencyTypeName = "Windows Audio (Low Latency Mode) (Kalibre)";

// Whether Kalibre's own are used: on the Mac by default (0199 layer 2; KALIBRE_JUCE_DEVICES=on
// or KALIBRE_OWN_DEVICES=off for JUCE's), on Windows and Linux when KALIBRE_OWN_DEVICES=on.
bool wanted();

// The kind of device to add to a device manager; nullptr where there's none yet.
std::unique_ptr<juce::AudioIODeviceType> makeType();

// Every kind of Kalibre's own on this system (the Mac: CoreAudio; Linux: ALSA, JACK;
// Windows: WASAPI's three ways).
std::vector<std::unique_ptr<juce::AudioIODeviceType>> makeTypes();

// Kalibre's own kind in place of one of JUCE's ("ALSA" -> "ALSA (Kalibre)"), or the
// same name if there's none (or it's one of Kalibre's own already).
juce::String ownTypeFor (const juce::String& juceTypeName);

// Tests: as if another app had changed an own device's sample rate.
void simulateRateChange (juce::AudioIODevice&);

} // namespace kal::owndevices
