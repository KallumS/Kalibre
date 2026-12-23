// Where a kf::audio::Reader's bytes come from: a file, memory or a mapped
// file. Private to Source/Framework/AudioFormats.cpp and AudioCodecs.cpp.
// The readers' answers depend on how it moves: a file's position may be set
// past its end (reading there gives nothing), memory's is kept within it
// ("clamps").
#pragma once

#include "AudioFormats.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace kf::audio
{
struct Reader::Source
{
    virtual ~Source() = default;

    long long position = 0;
    long long total = 0;
    bool clamps = false;

    virtual int readAt (long long at, void* dest, int numBytes) = 0;
    virtual const unsigned char* mapped() const { return nullptr; }   // the whole file, when it's mapped

    int read (void* dest, int numBytes)
    {
        if (numBytes <= 0 || position < 0 || position >= total) return 0;
        const auto n = (int) std::min<long long> (numBytes, total - position);
        const auto got = readAt (position, dest, n);
        position += got;
        return got;
    }

    void setPosition (long long p)
    {
        position = clamps ? std::clamp<long long> (p, 0, total) : std::max<long long> (p, 0);
    }

    long long remaining() const { return total - position; }
    bool exhausted() const { return position >= total; }

    void skip (long long n)
    {
        if (n > 0 && position < total) position = std::min (position + n, total);
    }

    std::string readBlock (long long n)   // up to n bytes; all that's left when n is too many
    {
        if (n < 0 || n > remaining()) n = std::max<long long> (0, remaining());
        std::string bytes ((size_t) n, '\0');
        const auto got = read (bytes.data(), (int) n);
        bytes.resize ((size_t) std::max (0, got));
        return bytes;
    }

    template <int N>
    bool readExactly (unsigned char (&b)[N]) { return read (b, N) == N; }

    int readIntLE()            { unsigned char b[4]; return readExactly (b) ? (int) (b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t) b[3] << 24)) : 0; }
    int readIntBE()            { unsigned char b[4]; return readExactly (b) ? (int) (((uint32_t) b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]) : 0; }
    short readShortLE()        { unsigned char b[2]; return readExactly (b) ? (short) (b[0] | (b[1] << 8)) : 0; }
    short readShortBE()        { unsigned char b[2]; return readExactly (b) ? (short) ((b[0] << 8) | b[1]) : 0; }
    char readByte()            { unsigned char b[1]; return readExactly (b) ? (char) b[0] : 0; }
    long long readInt64LE()
    {
        unsigned char b[8];
        if (! readExactly (b)) return 0;
        uint64_t v = 0;
        for (int i = 7; i >= 0; --i) v = (v << 8) | b[i];
        return (long long) v;
    }
};

// Whether bytes are UTF-8, to a zero or the end: no overlong forms, no surrogates,
// nothing past U+10FFFF (AudioFormats.cpp; a tag's text is read by it).
bool isUtf8 (const unsigned char* bytes, int size);

// A compressed file's decoder: whole numbers (or a float's bits, for Ogg) into dest[c] from
// startOffset, as many channels as given; false when it can't read at all.
struct Reader::Codec
{
    virtual ~Codec() = default;
    virtual bool readSamples (int* const* dest, int numDestChannels, int startOffset, long long startSample, int numSamples) = 0;
};

// Where a kf::audio::Writer's bytes go: a file or memory.
struct Writer::Sink
{
    virtual ~Sink() = default;
    virtual bool writeAt (long long at, const void* data, size_t n) = 0;
    virtual bool flush() { return true; }   // what's been written handed to the system
    long long position = 0;
    bool refused = false;   // some of what was given wouldn't go: the file isn't whole (0220)

    bool write (const void* data, size_t n)
    {
        if (n == 0) return true;
        if (! writeAt (position, data, n)) { refused = true; return false; }
        position += (long long) n;
        return true;
    }
    bool write (const std::string& b) { return write (b.data(), b.size()); }
    void writeByte (unsigned char b) { write (&b, 1); }
    void writeZeros (size_t n) { const std::string z (n, '\0'); write (z); }
    void intLE (int v)   { const unsigned char b[4] = { (unsigned char) v, (unsigned char) (v >> 8), (unsigned char) (v >> 16), (unsigned char) ((uint32_t) v >> 24) }; write (b, 4); }
    void intBE (int v)   { const unsigned char b[4] = { (unsigned char) ((uint32_t) v >> 24), (unsigned char) (v >> 16), (unsigned char) (v >> 8), (unsigned char) v }; write (b, 4); }
    void shortLE (int v) { const unsigned char b[2] = { (unsigned char) v, (unsigned char) (v >> 8) }; write (b, 2); }
    void shortBE (int v) { const unsigned char b[2] = { (unsigned char) (v >> 8), (unsigned char) v }; write (b, 2); }
    void int64LE (long long v) { for (int i = 0; i < 8; ++i) writeByte ((unsigned char) ((uint64_t) v >> (i * 8))); }
};

} // namespace kf::audio
