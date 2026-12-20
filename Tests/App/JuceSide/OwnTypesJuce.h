/*
    Where JUCE's text and files meet Kalibre's own, for what still holds JUCE's: JUCE's
    half of the views (UiJuce, JuceLook, DrawJuce, the plug-in pictures' JUCE side), the
    tests and the tools (0199 layer 7, piece 6, step 11; until piece 8). Kalibre's own
    files need only OwnTypes.h.
*/

#pragma once

#include "OwnTypes.h"

#include <juce_core/juce_core.h>

namespace kal
{
inline kf::String own (const juce::String& s) { return kf::String (s.toStdString()); }

inline juce::String toJuce (const kf::String& s)
{
    const auto& b = s.toStdString();
    return juce::String::fromUTF8 (b.data(), (int) b.size());
}

inline kf::File own (const juce::File& f) { return f == juce::File() ? kf::File() : kf::File (own (f.getFullPathName())); }
inline juce::File toJuce (const kf::File& f) { return f == kf::File() ? juce::File() : juce::File (toJuce (f.getFullPathName())); }

// A device's state, as the host's block holds it (all of it replaced, as JUCE's copyXmlToBinary did).
inline void keepState (juce::MemoryBlock& block, const std::string& bytes) { block.replaceAll (bytes.data(), bytes.size()); }
}
