// kf::base64 (decision 0194, layer 6): JUCE's MemoryBlock text and its Base64, step for step.
// docs/framework/xml-json.md.
#include "Base64.h"

#include <algorithm>
#include <cstdint>

namespace kf::base64
{
namespace
{
const char blockTable[] = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
const char blockDecoding[] = {
    63, 0, 0, 0, 0, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
    0, 0, 0, 0, 0, 0, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52
};

int getBitRange (const unsigned char* data, std::size_t size, std::size_t bitRangeStart, std::size_t numBits)
{
    int res = 0;
    auto byte = bitRangeStart >> 3;
    auto offsetInByte = bitRangeStart & 7;
    std::size_t bitsSoFar = 0;
    while (numBits > 0 && byte < size)
    {
        const auto bitsThisTime = std::min (numBits, 8 - offsetInByte);
        const int mask = (0xff >> (8 - bitsThisTime)) << offsetInByte;
        res |= (((data[byte] & mask) >> offsetInByte) << bitsSoFar);
        bitsSoFar += bitsThisTime;
        numBits -= bitsThisTime;
        ++byte;
        offsetInByte = 0;
    }
    return res;
}

void setBitRange (std::string& data, std::size_t bitRangeStart, std::size_t numBits, int bitsToSet)
{
    auto byte = bitRangeStart >> 3;
    auto offsetInByte = bitRangeStart & 7;
    uint32_t mask = ~((((uint32_t) 0xffffffff) << (32 - numBits)) >> (32 - numBits));
    while (numBits > 0 && byte < data.size())
    {
        const auto bitsThisTime = std::min (numBits, 8 - offsetInByte);
        const uint32_t tempMask = (mask << offsetInByte) | ~((((uint32_t) 0xffffffff) >> offsetInByte) << offsetInByte);
        const uint32_t tempBits = (uint32_t) bitsToSet << offsetInByte;
        data[byte] = (char) (((uint32_t) (unsigned char) data[byte] & tempMask) | tempBits);
        ++byte;
        numBits -= bitsThisTime;
        bitsToSet >>= bitsThisTime;
        mask >>= bitsThisTime;
        offsetInByte = 0;
    }
}
} // namespace

String blockToText (const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const unsigned char*> (data);
    const auto numChars = ((size << 3) + 5) / 6;
    std::string out = std::to_string ((unsigned int) size);
    out += '.';
    out.reserve (out.size() + numChars);
    for (std::size_t i = 0; i < numChars; ++i)
        out += blockTable[getBitRange (bytes, size, i * 6, 6)];
    return String (std::move (out));
}

String blockToText (const std::string& bytes) { return blockToText (bytes.data(), bytes.size()); }

bool blockFromText (const String& text, std::string& bytes)
{
    const auto chars = text.characters();
    std::size_t dot = 0;
    while (dot < chars.size() && chars[dot] != '.' && chars[dot] != 0) ++dot;
    if (dot >= chars.size() || chars[dot] != '.') return false;
    std::string number;
    for (std::size_t i = 0; i < dot; ++i) text::append (number, chars[i]);
    const auto numBytesNeeded = String (number).getIntValue();
    bytes.assign (numBytesNeeded > 0 ? (std::size_t) numBytesNeeded : 0, '\0');
    std::size_t pos = 0;
    for (std::size_t i = dot + 1; i < chars.size() && chars[i] != 0; ++i)
    {
        const auto c = (int) chars[i] - 43;
        if (c >= 0 && c < (int) sizeof (blockDecoding))
        {
            setBitRange (bytes, pos * 6, 6, blockDecoding[c]);
            pos += 1;
        }
    }
    return true;
}

String toBase64 (const void* data, std::size_t size)
{
    static const char lookup[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto* source = static_cast<const unsigned char*> (data);
    std::string out;
    out.reserve ((size * 4) / 3 + 3);
    while (size > 0)
    {
        char frame[4];
        const auto byte0 = *source++;
        frame[0] = lookup[(byte0 & 0xfcu) >> 2];
        uint32_t bits = (byte0 & 0x03u) << 4;
        if (size > 1)
        {
            const auto byte1 = *source++;
            frame[1] = lookup[bits | ((byte1 & 0xf0u) >> 4)];
            bits = (byte1 & 0x0fu) << 2;
            if (size > 2)
            {
                const auto byte2 = *source++;
                frame[2] = lookup[bits | ((byte2 & 0xc0u) >> 6)];
                frame[3] = lookup[byte2 & 0x3fu];
                size -= 3;
            }
            else
            {
                frame[2] = lookup[bits];
                frame[3] = '=';
                size = 0;
            }
        }
        else
        {
            frame[1] = lookup[bits];
            frame[2] = '=';
            frame[3] = '=';
            size = 0;
        }
        out.append (frame, 4);
    }
    return String (std::move (out));
}

bool fromBase64 (const String& text, std::string& bytes)
{
    auto chars = text.characters();
    chars.push_back (0);
    std::size_t at = 0;
    while (chars[at] != 0)
    {
        uint8_t data[4];
        for (int i = 0; i < 4; ++i)
        {
            auto c = (uint32_t) chars[at];
            if (chars[at] != 0) ++at;
            if (c >= 'A' && c <= 'Z') c -= 'A';
            else if (c >= 'a' && c <= 'z') c -= 'a' - 26;
            else if (c >= '0' && c <= '9') c += 52 - '0';
            else if (c == '+') c = 62;
            else if (c == '/') c = 63;
            else if (c == '=') { c = 64; if (i <= 1) return false; }
            else return false;
            data[i] = (uint8_t) c;
        }
        bytes += (char) ((data[0] << 2) | (data[1] >> 4));
        if (data[2] < 64)
        {
            bytes += (char) ((data[1] << 4) | (data[2] >> 2));
            if (data[3] < 64) bytes += (char) ((data[2] << 6) | data[3]);
        }
    }
    return true;
}
} // namespace kf::base64
