/*
    JSON written as text, whatever is in it (0220). nlohmann's dump throws at text that
    isn't UTF-8, and a name from an old file or a plug-in can be: then a song couldn't be
    saved at all. Here such a character is written as the replacement one (U+FFFD), and
    everything else exactly as dump writes it.
*/
#pragma once

#include <nlohmann/json.hpp>
#include <string>

namespace kal
{
template <typename Json>   // nlohmann::json, or ordered_json with its order kept
std::string jsonText (const Json& j, int indent = -1, char with = ' ')
{
    return j.dump (indent, with, false, Json::error_handler_t::replace);
}
} // namespace kal
