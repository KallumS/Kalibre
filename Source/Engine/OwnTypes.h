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


#include <string>

namespace kal
{

// Already kf's: as it is (a call can take either while the app moves).
inline const kf::String& own (const kf::String& s) { return s; }
inline const kf::File& own (const kf::File& f) { return f; }


inline std::size_t sizeOf (int size) { return size > 0 ? (std::size_t) size : 0; }
}
