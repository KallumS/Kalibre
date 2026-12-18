// JUCE's hosting's plug-in given to Kalibre's ARA (0199 layer 7, piece 5c, step 8):
// the tests comparing Kalibre's hosting with JUCE's, and a helper the tests ask to
// host through JUCE (JucePlayed.h), start ARA this way. Kalibre itself knows only
// AraPlugin, its factory and its join; this is JUCE's createARAFactoryAsync and
// ARAHostDocumentController::bindDocumentToPluginInstance (JUCE 9.0.5), ported to
// give them (JuceAra.cpp). The test program's own until piece 8 takes the tests off JUCE.
#pragma once

#include "AraHost.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace kal::testing
{
// The plug-in's ARA factory (JUCE's, set up by JUCE's hosting) and its join.
AraPlugin juceAra (juce::AudioPluginInstance&);

// startAraHere for JUCE's hosting's plug-in: null when it has no ARA.
std::unique_ptr<AraSession> startJuceAra (juce::AudioPluginInstance&, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped = {});
} // namespace kal::testing
