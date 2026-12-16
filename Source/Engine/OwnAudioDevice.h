#pragma once

// Kalibre's own audio devices (decision 0193, layer 6 of stage 2), in the shape
// Kalibre's device manager keeps (kf::audio::DeviceType, 0199 layer 7, piece 5b):
// on the Mac `kf::coreaudio` underneath; on Linux `kf::alsa` and `kf::jack`; on
// Windows `kf::wasapi`. The only ones: JUCE's and KALIBRE_JUCE_DEVICES are gone.
// docs/framework/coreaudio.md, alsa.md, jack.md, wasapi.md, device-manager.md.

#include "AudioDevice.h"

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

// The Mac's kind of device (CoreAudio); nullptr elsewhere.
std::unique_ptr<kf::audio::DeviceType> makeType();

// Every kind of Kalibre's own on this system (the Mac: CoreAudio; Linux: ALSA, JACK;
// Windows: WASAPI's three ways).
std::vector<std::unique_ptr<kf::audio::DeviceType>> makeTypes();

// Kalibre's own kind in place of one of JUCE's ("ALSA" -> "ALSA (Kalibre)"), or the
// same name if there's none (or it's one of Kalibre's own already): an Audio.xml
// JUCE's kinds wrote names them so.
kf::String ownTypeFor (const kf::String& juceTypeName);

// Tests: as if another app had changed an own device's sample rate.
void simulateRateChange (kf::audio::Device&);

} // namespace kal::owndevices
