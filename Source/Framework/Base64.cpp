// kf::base64 (docs/framework/xml-json.md), written for Kalibre (decision 0201) from the
// two text forms Kalibre's saved states hold, as Base64.h describes them; the kept
// answers in Tests/App/TestOwnXml.cpp hold it to them.
#include "Base64.h"

#include <cstdint>

namespace kf::base64
{
namespace
{
// The block form: six bits a character, the bytes' bits read from the lowest of the first byte up.
constexpr const char* blockLetters = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";

// A character of the block form as its six bits. Characters from '+' to 'z' count (those not in
// the table as 0); -1 for any other, which is skipped.
int blockValue (char32_t c)
{
    if (c < U'+' || c > U'z') return -1;
    if (c == U'+') return 63;
    if (c >= U'0' && c <= U'9') return 53 + int (c - U'0');
    if (c >= U'A' && c <= U'Z') return 1 + int (c - U'A');
    if (c >= U'a' && c <= U'z') return 27 + int (c - U'a');
    return 0;
}

bool bitOf (const unsigned char* bytes, std::size_t size, std::size_t bit)
{
    return bit / 8 < size && ((bytes[bit / 8] >> (bit % 8)) & 1) != 0;
}

void setBit (std::string& bytes, std::size_t bit, bool on)
{
    if (bit / 8 >= bytes.size()) return;
    auto& b = reinterpret_cast<unsigned char&> (bytes[bit / 8]);
    const auto mask = static_cast<unsigned char> (1u << (bit % 8));
    b = static_cast<unsigned char> (on ? (b | mask) : (b & ~mask));
}

constexpr const char* standardLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr int padding = 64;

// A character of standard base 64 as its six bits, `padding` for '=', -1 for anything else.
int standardValue (char32_t c)
{
    if (c >= U'A' && c <= U'Z') return int (c - U'A');
    if (c >= U'a' && c <= U'z') return 26 + int (c - U'a');
    if (c >= U'0' && c <= U'9') return 52 + int (c - U'0');
    if (c == U'+') return 62;
    if (c == U'/') return 63;
    if (c == U'=') return padding;
    return -1;
}
} // namespace

String blockToText (const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const unsigned char*> (data);
    std::string out = std::to_string (static_cast<unsigned int> (size)) + ".";
    const std::size_t letters = (size * 8 + 5) / 6;
    for (std::size_t n = 0; n < letters; ++n)
    {
        int value = 0;
        for (int b = 0; b < 6; ++b)
            if (bitOf (bytes, size, n * 6 + (std::size_t) b)) value |= 1 << b;
        out += blockLetters[value];
    }
    return String (std::move (out));
}

String blockToText (const std::string& bytes) { return blockToText (bytes.data(), bytes.size()); }

bool blockFromText (const String& text, std::string& bytes)
{
    const auto chars = text.characters();
    std::size_t end = 0;   // the text stops at a nul
    while (end < chars.size() && chars[end] != 0) ++end;

    std::size_t dot = 0;
    while (dot < end && chars[dot] != U'.') ++dot;
    if (dot == end) return false;

    std::string length;
    for (std::size_t i = 0; i < dot; ++i) text::append (length, chars[i]);
    const int count = String (length).getIntValue();
    bytes.assign (count > 0 ? static_cast<std::size_t> (count) : 0, '\0');

    std::size_t bit = 0;
    for (std::size_t i = dot + 1; i < end; ++i)
    {
        const int value = blockValue (chars[i]);
        if (value < 0) continue;
        for (int b = 0; b < 6; ++b) setBit (bytes, bit + (std::size_t) b, ((value >> b) & 1) != 0);
        bit += 6;
    }
    return true;
}

String toBase64 (const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const unsigned char*> (data);
    std::string out;
    out.reserve ((size + 2) / 3 * 4);
    for (std::size_t at = 0; at < size; at += 3)
    {
        const std::size_t here = size - at < 3 ? size - at : 3;
        std::uint32_t group = std::uint32_t (bytes[at]) << 16;
        if (here > 1) group |= std::uint32_t (bytes[at + 1]) << 8;
        if (here > 2) group |= std::uint32_t (bytes[at + 2]);
        out += standardLetters[(group >> 18) & 63];
        out += standardLetters[(group >> 12) & 63];
        out += here > 1 ? standardLetters[(group >> 6) & 63] : '=';
        out += here > 2 ? standardLetters[group & 63] : '=';
    }
    return String (std::move (out));
}

bool fromBase64 (const String& text, std::string& bytes)
{
    const auto chars = text.characters();
    std::size_t at = 0;
    const auto next = [&]() -> char32_t { return at < chars.size() ? chars[at] : 0; };

    // Four characters at a time, until the text ends where a group would start.
    while (next() != 0)
    {
        int v[4];
        for (int i = 0; i < 4; ++i)
        {
            const char32_t c = next();
            if (c != 0) ++at;
            v[i] = standardValue (c);
            if (v[i] < 0 || (v[i] == padding && i < 2)) return false;   // keeping what came before
        }
        bytes += static_cast<char> ((v[0] << 2) | (v[1] >> 4));
        if (v[2] == padding) continue;
        bytes += static_cast<char> ((v[1] << 4) | (v[2] >> 2));
        if (v[3] == padding) continue;
        bytes += static_cast<char> ((v[2] << 6) | v[3]);
    }
    return true;
}
} // namespace kf::base64
