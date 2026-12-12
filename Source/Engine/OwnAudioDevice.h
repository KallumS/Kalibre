#pragma once

// Kalibre's own audio devices (decision 0193, layer 6 of stage 2), given to
// JUCE's device manager as one more kind of device, so the rest of Kalibre
// (the engine, Settings' audio page) is unchanged. On the Mac, `kf::coreaudio`
// underneath. Off unless KALIBRE_OWN_DEVICES=on; docs/framework/coreaudio.md.

#include <juce_audio_devices/juce_audio_devices.h>

#include <memory>

namespace kal::owndevices
{

// The name the kind of device goes by in the device manager (and Audio.xml).
inline constexpr const char* typeName = "CoreAudio (Kalibre)";

// Whether KALIBRE_OWN_DEVICES asks for Kalibre's own (and this system has them).
bool wanted();

// The kind of device to add to a device manager; nullptr where there's none yet.
std::unique_ptr<juce::AudioIODeviceType> makeType();

// Tests: as if another app had changed an own device's sample rate.
void simulateRateChange (juce::AudioIODevice&);

} // namespace kal::owndevices
