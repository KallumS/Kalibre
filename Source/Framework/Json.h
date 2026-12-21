/*
    kf::json - Kalibre's own JSON (decision 0194, layer 5 of stage 3; written
    again for Kalibre, 0201). docs/framework/xml-json.md explains it.

    The app keeps its workspace, presets, keys, crash reports and the editing
    file as JSON, and every one saved before must read and write the same.
    The values are Core's (nlohmann's ordered_json: an object keeps its keys
    in the order they were set). Written with "\r\n" and two-space indents,
    "key": value, numbers through serialiseDouble, control characters as
    \u001f; read allowing single quotes, the text starting with { or [, a
    repeated key keeping its first place and its last value, whole numbers as
    whole, anything after the end ignored.

    Held to the answers kept from JUCE's JSON in Tests/App/TestOwnXml.cpp.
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
    bool asciiOnly = false;   // other characters than ASCII as \u escapes
};

String toString (const Value&, const Format& = {});
String toString (const Value&, bool allOnOneLine, int maxDecimalPlaces = 15);

// A list or an object: null for empty text or an error; error says where ("1:5: error: ...").
Value parse (const String& text);
bool parse (const String& text, Value& result, String* error = nullptr);
// Any value at the top (a string, a number...).
Value fromString (const String& text);

// A value read as the old files' readers read it: (int), (bool), (double) and
// toString() (a whole number that fits in 32 bits an int, a bigger one an int64; text read
// as a number, "true" or "yes" as a switch; a list or an object true, 0, "[Array]"; null
// false, 0, ""). For the workspace, the editing file, crash reports.
int toInt (const Value&);
bool toBool (const Value&);
double toDouble (const Value&);
String toText (const Value&);
// An object's property by name: null if it isn't an object or hasn't it.
bool has (const Value& object, const char* name);
const Value& property (const Value& object, const char* name);

} // namespace kf::json
