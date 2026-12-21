/*
    kf::base64 - bytes as text, the two ways Kalibre's saved states hold them
    (decision 0194, layer 6 of stage 3; written for Kalibre, 0201).
    docs/framework/xml-json.md explains them.

    A device keeps the plug-ins inside it (a Container's, a Split's, a drum
    pad's) as text in its own state, in the form JUCE's MemoryBlock wrote:
    the length, a dot, then six bits a character from JUCE's own table
    (".ABC...+", low bits first). blockToText and blockFromText write and read
    exactly that. The JSFX player keeps its script's data as standard base 64
    (JUCE's Base64 class, "A-Za-z0-9+/" with "="): toBase64 and fromBase64.

    Read as JUCE's read: blockFromText skips characters outside its table and
    stops at the end; fromBase64 says false at the first character it can't
    take, keeping the bytes before it. No JUCE. Proved against JUCE's in
    Tests/App/TestOwnXml.cpp.
*/

#pragma once

#include "Text.h"

#include <cstddef>
#include <string>

namespace kf::base64
{
String blockToText (const void* data, std::size_t size);
String blockToText (const std::string& bytes);
// False (and nothing) without the dot. A negative length reads as none (JUCE's fails there).
bool blockFromText (const String& text, std::string& bytes);

String toBase64 (const void* data, std::size_t size);
// Bytes are added to what's there, as JUCE's stream; false where JUCE's stops.
bool fromBase64 (const String& text, std::string& bytes);
}
