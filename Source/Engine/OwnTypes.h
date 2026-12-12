/*
    Where JUCE's types meet Kalibre's own (decision 0194, layer 6 of stage 3).

    While the engine's devices are still JUCE's AudioProcessors, their names,
    parameter IDs and the block a host hands them are JUCE's; what they keep
    inside moves to kf. These are the only crossings: text both ways (UTF-8,
    no change), files (the same path), and a device's saved bytes into
    the host's block.
*/

#pragma once

#include "Files.h"
#include "Text.h"

#include <juce_core/juce_core.h>

#include <string>

namespace kal
{
inline kf::String own (const juce::String& s) { return kf::String (s.toStdString()); }

inline juce::String toJuce (const kf::String& s)
{
    const auto& b = s.toStdString();
    return juce::String::fromUTF8 (b.data(), (int) b.size());
}

// Already kf's: as it is (a call can take either while the app moves).
inline const kf::String& own (const kf::String& s) { return s; }
inline const kf::File& own (const kf::File& f) { return f; }

inline kf::File own (const juce::File& f) { return f == juce::File() ? kf::File() : kf::File (own (f.getFullPathName())); }
inline juce::File toJuce (const kf::File& f) { return f == kf::File() ? juce::File() : juce::File (toJuce (f.getFullPathName())); }

// A device's state, as the host's block holds it (all of it replaced, as JUCE's copyXmlToBinary did).
inline void keepState (juce::MemoryBlock& block, const std::string& bytes) { block.replaceAll (bytes.data(), bytes.size()); }
inline std::size_t sizeOf (int size) { return size > 0 ? (std::size_t) size : 0; }
}
