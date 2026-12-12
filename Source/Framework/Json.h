/*
    kf::json - Kalibre's own JSON (decision 0194, layer 5 of stage 3).
    docs/framework/xml-json.md explains it.

    The app keeps its workspace, presets, keys, crash reports and the editing
    file as JSON, written by JUCE's JSON until now. The values are Core's
    (nlohmann's ordered_json: an object keeps its keys in the order they were
    set, as JUCE's DynamicObject did); kf::json writes them exactly as JUCE
    did ("\r\n" and two-space indents, "key": value, numbers through
    serialiseDouble, control characters as \u001f) and reads with JUCE's
    rules (single quotes allowed, the text must start with { or [, a repeated
    key keeps its first place and its last value, whole numbers as whole,
    anything after the end ignored).

    No JUCE. Proved against JUCE's in Tests/App/TestOwnXml.cpp.
*/

#pragma once

#include "Text.h"

#include <nlohmann/json.hpp>

namespace kf::json
{

using Value = nlohmann::ordered_json;

enum class Spacing { none, singleLine, multiLine };

struct Format
{
    Spacing spacing = Spacing::multiLine;
    int maxDecimalPlaces = 15;
    int indent = 0;
    bool asciiOnly = false;   // JUCE's Encoding::ascii: other characters as \u escapes
};

String toString (const Value&, const Format& = {});
String toString (const Value&, bool allOnOneLine, int maxDecimalPlaces = 15);

// JUCE's JSON::parse: null for empty text or an error; error says where ("1:5: error: ...").
Value parse (const String& text);
bool parse (const String& text, Value& result, String* error = nullptr);
// JUCE's JSON::fromString: any value at the top (a string, a number...).
Value fromString (const String& text);

} // namespace kf::json
