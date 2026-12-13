/*
    kf::audio - MP3 by Kalibre's own reader (decision 0195, layer 5, its
    second half): where JUCE reads MP3 with a decoder of its own
    (MP3AudioFormat: on Linux, and on Windows, where it comes before
    Windows Media), not the system's.

    The frames are found as JUCE 9.0.5's MP3Reader and MP3Stream find them
    (juce_MP3AudioFormat.cpp), step for step: the ID3 tag skipped, a search
    of up to 32 KB for the next header, the Xing or Info frame read for the
    length, the estimate from the file's size without one, seeks to a frame
    four at a time and a fresh start there, the frame that gives nothing
    after a fresh start, the silent block at the end. So a file has the same
    length here as there, and every sample is at the same place. Each frame
    is then decoded by minimp3 (codecs/KfMp3.c), not by JUCE's decoder, with
    JUCE's decoder's ways kept where they differ (KfMp3.c says which): the
    two agree to within the last bits of a float, not exactly (proved by
    Tests/App/TestOwnAudioFiles.cpp). One difference is kept on purpose:
    JUCE's layer 1 reader drops the lowest bits of samples longer than 9
    bits, and Kalibre's reads them whole.

    Built only in the app's build (cmake/App.cmake), where minimp3 is.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "KfMp3.h"

namespace kf::audio
{
namespace
{
// JUCE's BufferedInputStream (8 KB) over the file, as far as the MP3 reader
// uses it: a position that may go past the end, reads that stop there (a
// byte read past it is 0), and skips that stop there too.
struct Bytes
{
    explicit Bytes (Reader::Source& s) : source (s), window (8192) {}

    Reader::Source& source;
    std::vector<unsigned char> window;
    long long position = 0, windowStart = 0, windowEnd = 0;

    long long total() const noexcept { return source.total; }
    bool exhausted() const noexcept { return position >= source.total; }
    void setPosition (long long p) noexcept { position = std::max<long long> (0, p); }

    int read (unsigned char* dest, int n)
    {
        int done = 0;
        while (done < n && position < total())
        {
            if (position < windowStart || position >= windowEnd)
                fill (position);
            if (position >= windowEnd)
                break;
            const auto k = (int) std::min<long long> (n - done, windowEnd - position);
            std::memcpy (dest + done, window.data() + (position - windowStart), (size_t) k);
            done += k;
            position += k;
        }
        return done;
    }

    unsigned char readByte()
    {
        if (position >= windowStart && position < windowEnd)
            return window[(size_t) (position++ - windowStart)];
        unsigned char b = 0;
        read (&b, 1);
        return b;
    }

    // InputStream::readInt (little-endian): 0 unless all four are there.
    uint32_t readIntLE() { unsigned char b[4]; return read (b, 4) == 4 ? (uint32_t) b[0] | ((uint32_t) b[1] << 8) | ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24) : 0; }

    void skip (long long n)   // InputStream::skipNextBytes
    {
        if (n > 0 && position < total())
            position = std::min (position + n, total());
    }

private:
    void fill (long long at)
    {
        windowStart = at;
        const auto want = (int) std::min<long long> ((long long) window.size(), total() - at);
        const auto got = want > 0 ? source.readAt (at, window.data(), want) : 0;
        windowEnd = at + std::max (0, got);
    }
};

// JUCE's MP3Frame: what a frame's header says.
struct Frame
{
    int layer = 0, frameSize = 0, numChannels = 0, lsf = 0;
    bool mpeg25 = false, crc16FollowsHeader = false;
    int bitrateIndex = 0, sampleRateIndex = 0, padding = 0, mode = 0;

    int frequency() const noexcept
    {
        static constexpr int frequencies[] = { 44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000 };
        return frequencies[std::clamp (sampleRateIndex, 0, 8)];
    }

    // MP3Frame::decodeHeader: every field set, then a free-format frame
    // (bitrate 0) refused.
    bool decodeHeader (uint32_t header) noexcept
    {
        mpeg25 = (header & (1u << 20)) == 0;
        lsf = mpeg25 ? 1 : ((header & (1u << 19)) ? 0 : 1);
        layer = (int) (4 - ((header >> 17) & 3));
        sampleRateIndex = (int) ((header >> 10) & 3) + (mpeg25 ? 6 : (lsf * 3));
        crc16FollowsHeader = ((header >> 16) & 1) == 0;
        bitrateIndex = (int) ((header >> 12) & 15);
        padding = (int) ((header >> 9) & 1);
        mode = (int) ((header >> 6) & 3);
        numChannels = (mode == 3) ? 1 : 2;

        static constexpr int frameSizes[2][3][16] =
        {
            { { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 },
              { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },
              { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 } },

            { { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 },
              { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },
              { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 } }
        };

        if (bitrateIndex == 0 || sampleRateIndex > 8)
        {
            frameSize = 0;
            return false;
        }

        switch (layer)
        {
            case 1: frameSize = (((frameSizes[lsf][0][bitrateIndex] * 12000) / frequency() + padding) * 4) - 4; break;
            case 2: frameSize = (frameSizes[lsf][1][bitrateIndex] * 144000) / frequency() + (padding - 4); break;
            case 3: frameSize = (frameSizes[lsf][2][bitrateIndex] * 144000) / (frequency() << lsf) + (padding - 4); break;
            default: break;
        }
        return true;
    }
};

// JUCE's MP3Stream::isValidHeader.
bool isValidHeader (uint32_t header, int oldLayer) noexcept
{
    const auto newLayer = (int) (4 - ((header >> 17) & 3));
    return (header & 0xffe00000) == 0xffe00000
        && newLayer != 4
        && (oldLayer <= 0 || newLayer == oldLayer)
        && ((header >> 12) & 15) != 15
        && ((header >> 10) & 3) != 3
        && (header & 3) != 2;
}

// JUCE's VBRTagData::read: a Xing or Info frame, its count of frames and
// how far to step over it.
struct VbrTag
{
    unsigned int frames = 0;
    int headersize = 0;

    bool read (const unsigned char* data) noexcept
    {
        const int layer = (data[1] >> 1) & 3;
        if (layer != 1)
            return false;

        const int type = (data[1] >> 3) & 1;
        const int sampleRateIndex = (data[2] >> 2) & 3;
        const int mode = (data[3] >> 6) & 3;

        static constexpr short bitRates[3][16] =
        {
            { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, -1 },
            { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, -1 },
            { 0, 8, 16, 24, 32, 40, 48, 56, 64, -1, -1, -1, -1, -1, -1, -1 },
        };
        const int bitrate = bitRates[type][(data[2] >> 4) & 15];

        static constexpr int sampleRates[3][4] =
        {
            { 22050, 24000, 16000, -1 },
            { 44100, 48000, 32000, -1 },
            { 11025, 12000, 8000, -1 },
        };
        const int sampleRate = (data[1] >> 4) == 0xe ? sampleRates[2][sampleRateIndex] : sampleRates[type][sampleRateIndex];

        data += type != 0 ? (mode != 3 ? (32 + 4) : (17 + 4))
                          : (mode != 3 ? (17 + 4) : (9 + 4));

        const bool tagged = (data[0] == 'X' && data[1] == 'i' && data[2] == 'n' && data[3] == 'g')
                         || (data[0] == 'I' && data[1] == 'n' && data[2] == 'f' && data[3] == 'o');
        if (! tagged)
            return false;

        data += 4;
        const auto flags = ((uint32_t) data[0] << 24) | ((uint32_t) data[1] << 16) | ((uint32_t) data[2] << 8) | data[3];
        data += 4;
        if (flags & 1)
            frames = ((uint32_t) data[0] << 24) | ((uint32_t) data[1] << 16) | ((uint32_t) data[2] << 8) | data[3];

        headersize = ((type + 1) * 72000 * bitrate) / sampleRate;
        return true;
    }
};

// JUCE's roundToInt: to the nearest, a half to even.
int roundToInt (double v) noexcept
{
    union { int asInt[2]; double asDouble; } n;
    n.asDouble = v + 6755399441055744.0;
    if constexpr (std::endian::native == std::endian::little) return n.asInt[0];
    else return n.asInt[1];
}

struct Mp3Codec final : Reader::Codec
{
    Mp3Codec (Reader& r, Reader::Source& s) : reader (r), in (s)
    {
        reset();
        skipID3();
        const auto streamStart = in.position;

        if (readNextBlock())
        {
            reader.bitsPerSample = 32;
            reader.usesFloatingPointData = true;
            reader.sampleRate = frame.frequency();
            reader.numChannels = (unsigned int) frame.numChannels;
            reader.lengthInSamples = findLength (streamStart);
            // Room for every fourth frame's place, so reading doesn't grow it.
            frameStreamPositions.reserve ((size_t) (in.total() / (4 * std::max (24, frame.frameSize + 4)) + 64));
        }
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (currentPosition != startSample)
        {
            if (! seek ((int) (startSample / 1152 - 1)))
            {
                currentPosition = -1;
                createEmptyDecodedData();
            }
            else
            {
                decodedStart = decodedEnd = 0;
                const long long streamPos = (long long) currentFrameIndex * 1152;
                auto toSkip = (int) (startSample - streamPos);

                while (toSkip > 0)
                {
                    if (! readNextBlock())
                    {
                        createEmptyDecodedData();
                        break;
                    }

                    const int numReady = decodedEnd - decodedStart;
                    if (numReady > toSkip)
                    {
                        decodedStart += toSkip;
                        break;
                    }
                    toSkip -= numReady;
                }
                currentPosition = startSample;
            }
        }

        while (numSamples > 0)
        {
            if (decodedEnd <= decodedStart && ! readNextBlock())
            {
                for (int i = numDest; --i >= 0;)
                    if (dest[i] != nullptr)
                        std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (float));
                return false;
            }

            const int numToCopy = std::min (decodedEnd - decodedStart, numSamples);
            if (dest[0] != nullptr)
                std::memcpy (dest[0] + startOffset, decoded0 + decodedStart, (size_t) numToCopy * sizeof (float));
            if (numDest > 1 && dest[1] != nullptr)
                std::memcpy (dest[1] + startOffset, (reader.numChannels < 2 ? decoded0 : decoded1) + decodedStart, (size_t) numToCopy * sizeof (float));

            startOffset += numToCopy;
            decodedStart += numToCopy;
            currentPosition += numToCopy;
            numSamples -= numToCopy;
        }
        return true;
    }

private:
    Reader& reader;
    Bytes in;
    Frame frame;
    VbrTag vbrTag;
    int numFrames = 0, currentFrameIndex = 0;

    // MP3Stream's state between calls.
    bool headerParsed = false, sideParsed = false, dataParsed = false, needToSyncBitStream = true;
    int sideInfoSize = 0, dataSize = 0, frameSize = 0, lastFrameSize = -1;
    int mainDataStart = 0;

    // MP3Stream's two buffers, kept byte for byte as JUCE keeps them: a
    // frame's side information and data, read in at 512, with the end of
    // the frame before copied in just ahead (its bit reservoir), and what
    // a short read leaves behind. minimp3 is given the very bits JUCE's
    // decoder reads from them.
    enum { bufferStart = 512, bufferSize = 2880 + 1024 };
    unsigned char bufferSpace[2][bufferSize] {};
    int bufferSpaceIndex = 0, bufferPointer = bufferStart;
    unsigned char headerBytes[4] {}, sideBytes[40] {};
    unsigned char* buffer() noexcept { return bufferSpace[bufferSpaceIndex]; }
    enum { storedStartPosInterval = 4 };
    std::vector<long long> frameStreamPositions;

    // MP3Reader's.
    long long currentPosition = 0;
    enum { decodedDataSize = 1152 };
    float decoded0[decodedDataSize] {}, decoded1[decodedDataSize] {};
    int decodedStart = 0, decodedEnd = 0;

    // minimp3's.
    mp3dec_t decoder {};
    float tails[2 * 576] {};   // each channel's windowed overlap (KfMp3.h)
    float pcm[MINIMP3_MAX_SAMPLES_PER_FRAME] {};
    unsigned char frameBytes[4096] {};

    void reset() noexcept
    {
        headerParsed = sideParsed = dataParsed = false;
        lastFrameSize = -1;
        needToSyncBitStream = true;
        frameSize = sideInfoSize = dataSize = 0;
        bufferSpaceIndex = 0;
        bufferPointer = bufferStart;
        std::memset (bufferSpace, 0, sizeof (bufferSpace));
        std::memset (&decoder, 0, sizeof (decoder));
        std::memset (tails, 0, sizeof (tails));
    }

    void createEmptyDecodedData() noexcept
    {
        std::memset (decoded0, 0, sizeof (decoded0));
        std::memset (decoded1, 0, sizeof (decoded1));
        decodedStart = 0;
        decodedEnd = decodedDataSize;
    }

    bool readNextBlock()
    {
        for (int attempts = 10; --attempts >= 0;)
        {
            int samplesDone = 0;
            const int result = decodeNextBlock (true, samplesDone);

            if (result > 0 && in.exhausted())
            {
                createEmptyDecodedData();
                return true;
            }

            if (result <= 0)
            {
                decodedStart = 0;
                decodedEnd = samplesDone;
                return result == 0;
            }
        }
        return false;
    }

    void skipID3()
    {
        const auto originalPosition = in.position;
        const auto firstWord = in.readIntLE();

        if ((firstWord & 0xffffff) == 0x334449)
        {
            unsigned char buffer[6];
            if (in.read (buffer, 6) == 6
                 && buffer[0] != 0xff
                 && ((buffer[2] | buffer[3] | buffer[4] | buffer[5]) & 0x80) == 0)
            {
                const auto length = ((uint32_t) buffer[2] << 21) | ((uint32_t) buffer[3] << 14)
                                  | ((uint32_t) buffer[4] << 7) | (uint32_t) buffer[5];
                in.skip (length);
                return;
            }
        }
        in.setPosition (originalPosition);
    }

    long long findLength (long long streamStartPos)
    {
        long long frames = numFrames;
        if (frames <= 0)
        {
            const auto streamSize = in.total();
            if (streamSize > 0)
            {
                const int bytesPerFrame = frame.frameSize + 4;
                if (bytesPerFrame == 417 || bytesPerFrame == 418)
                    frames = roundToInt ((double) (streamSize - streamStartPos) / 417.95918);
                else
                    frames = (streamSize - streamStartPos) / bytesPerFrame;
            }
        }
        return frames * 1152;
    }

    // MP3Stream::scanForNextFrameHeader (never asked to match the last
    // frame's kind: only free-format frames, which JUCE refuses, ask that).
    int scanForNextFrameHeader()
    {
        const auto oldPos = in.position;
        int offset = -3;
        uint32_t header = 0;

        for (;;)
        {
            if (in.exhausted() || in.position > oldPos + 32768)
            {
                offset = -1;
                break;
            }

            header = (header << 8) | in.readByte();

            if (offset >= 0 && isValidHeader (header, frame.layer))
                break;

            ++offset;
        }

        if (offset >= 0)
        {
            if ((currentFrameIndex & (storedStartPosInterval - 1)) == 0)
            {
                // JUCE's Array::set: replaced where it's there, otherwise added at the end.
                const auto index = (size_t) (currentFrameIndex / storedStartPosInterval);
                if (index < frameStreamPositions.size()) frameStreamPositions[index] = oldPos + offset;
                else frameStreamPositions.push_back (oldPos + offset);
            }
            ++currentFrameIndex;
        }

        in.setPosition (oldPos);
        return offset;
    }

    bool readVBRHeader (int frameOffset)
    {
        const auto oldPos = in.position;
        in.setPosition (oldPos + frameOffset);
        unsigned char xing[194] {};
        in.read (xing, (int) sizeof (xing));

        if (vbrTag.read (xing))
        {
            numFrames = (int) vbrTag.frames;
            in.setPosition (oldPos + frameOffset + std::max (vbrTag.headersize, 1));
            return true;
        }

        in.setPosition (oldPos);
        return false;
    }

    // MP3Stream::decodeNextBlock: 1 when a step gave nothing to hear (a
    // header, a Xing frame, the end of a frame), 0 when a frame was decoded,
    // -1 at the end. (JUCE's steps for a free-format frame are left out:
    // decodeHeader refuses one, so they never run.)
    int decodeNextBlock (bool decode, int& done)
    {
        if (! headerParsed)
        {
            auto nextFrameOffset = scanForNextFrameHeader();

            if (lastFrameSize == -1 || needToSyncBitStream)
            {
                needToSyncBitStream = false;
                if (readVBRHeader (std::max (0, nextFrameOffset)))
                    return 1;
            }

            if (nextFrameOffset < 0)
                return -1;

            if (nextFrameOffset > 0)
            {
                // What's between frames joins the frame before, as JUCE keeps it.
                needToSyncBitStream = true;
                auto size = bufferPointer - bufferStart;
                if (size > 2880)
                {
                    size = 0;
                    bufferPointer = bufferStart;
                }
                const auto toSkip = (size + nextFrameOffset) - 2880;
                if (toSkip > 0)
                {
                    in.skip (toSkip);
                    nextFrameOffset -= toSkip;
                }
                in.read (buffer() + bufferPointer, nextFrameOffset);
                lastFrameSize += nextFrameOffset;
            }

            const auto got = in.read (headerBytes, 4);
            const auto header = got == 4 ? ((uint32_t) headerBytes[0] << 24) | ((uint32_t) headerBytes[1] << 16)
                                            | ((uint32_t) headerBytes[2] << 8) | (uint32_t) headerBytes[3]
                                         : 0u;
            if (! frame.decodeHeader (header))
                return -1;

            headerParsed = true;
            frameSize = frame.frameSize;
            sideInfoSize = frame.lsf != 0 ? ((frame.numChannels == 1) ? 9 : 17)
                                          : ((frame.numChannels == 1) ? 17 : 32);
            if (frame.crc16FollowsHeader)
                sideInfoSize += 2;

            bufferSpaceIndex = 1 - bufferSpaceIndex;
            bufferPointer = bufferStart;

            if (lastFrameSize < 0)
                return 1;
        }

        if (! sideParsed)
        {
            if (frame.layer == 3)
            {
                in.read (buffer() + bufferPointer, sideInfoSize);
                std::memcpy (sideBytes, buffer() + bufferPointer, (size_t) sideInfoSize);
                bufferPointer += sideInfoSize;
                const auto bits = std::max (0, layer3DataBits());
                dataSize = (bits + 7) / 8;
                dataSize = std::min (dataSize, frame.frameSize - sideInfoSize);
            }
            else
            {
                dataSize = frame.frameSize;
                sideInfoSize = 0;
            }
            sideParsed = true;
        }

        int result = 1;

        if (! dataParsed)
        {
            in.read (buffer() + bufferPointer, dataSize);
            if (decode)
                decodeFrame (done);
            bufferPointer = bufferStart + sideInfoSize + dataSize;
            dataParsed = true;
            result = 0;
        }

        if (result == 0)
            return result;

        auto bytes = frameSize - (sideInfoSize + dataSize);
        if (bytes > 0)
        {
            const auto toSkip = bytes - 512;
            if (toSkip > 0)
            {
                in.skip (toSkip);
                bytes -= toSkip;
                frameSize -= toSkip;
            }
            in.read (buffer() + bufferPointer, bytes);
            bufferPointer += bytes;
        }

        lastFrameSize = frameSize;
        frameSize = 0;
        headerParsed = sideParsed = dataParsed = false;
        return result;
    }

    // JUCE's decodeLayer3SideInfo, as far as the stream needs it: where the
    // frame's data starts behind it, and how many bits its granules take
    // past that.
    int layer3DataBits() noexcept
    {
        int bit = frame.crc16FollowsHeader ? 16 : 0;
        auto get = [this, &bit] (int n)
        {
            uint32_t v = 0;
            for (int i = 0; i < n; ++i, ++bit)
                v = (v << 1) | ((sideBytes[bit >> 3] >> (7 - (bit & 7))) & 1u);
            return (int) v;
        };
        const int channels = frame.numChannels;
        int databits = 0;
        if (frame.lsf == 0)
        {
            mainDataStart = get (9);
            bit += (channels == 1 ? 5 : 3) + 4 * channels;
            for (int gr = 0; gr < 2; ++gr)
                for (int ch = 0; ch < channels; ++ch)
                {
                    databits += get (12);
                    bit += 59 - 12;
                }
        }
        else
        {
            mainDataStart = get (8);
            bit += channels == 1 ? 1 : 2;
            for (int ch = 0; ch < channels; ++ch)
            {
                databits += get (12);
                bit += 63 - 12;
            }
        }
        return databits - 8 * mainDataStart;
    }

    // One frame: as many samples as JUCE's decoder makes of it, made by
    // minimp3 from the same bits.
    void decodeFrame (int& done)
    {
        unsigned char* const out = frameBytes;
        std::memcpy (out, headerBytes, 4);
        // JUCE takes MPEG 2.5 as any version without bit 20 (the reserved
        // one too) and reads its layers 1 and 2; minimp3 knows MPEG 2.5 only
        // at layer 3. Its layers 1 and 2 decode as MPEG 2's (the same
        // tables; only the rate differs), so that's what minimp3 is told.
        if (frame.mpeg25)
            out[1] = (unsigned char) ((out[1] & ~0x18) | (frame.layer == 3 ? 0x00 : 0x10));
        // The mode extension means something only in joint stereo, as JUCE
        // reads it; minimp3 would take intensity stereo from it in any mode
        // (a dual-channel frame, a false header's).
        if ((out[3] & 0xc0) != 0x40)
            out[3] = (unsigned char) (out[3] & ~0x30);

        int count = 0, bytes = 0;
        if (frame.layer != 3)
        {
            // The frame and all the buffer holds after it: a frame whose
            // allocations ask for more bits than it has (a false header,
            // damaged data) is read on by JUCE's decoder into the bytes
            // after it there, stale ones too, so minimp3 is given the same.
            count = frame.layer == 1 ? 384 : 1152;
            bytes = std::min ((int) bufferSize - (int) bufferStart, (int) sizeof (frameBytes) - 4);
            std::memcpy (out + 4, buffer() + bufferStart, (size_t) bytes);
        }
        else
        {
            // rollBackBufferPointer: the frame before's last bytes put just
            // ahead of this one's data; none to reach back to after a fresh start.
            const int backstep = mainDataStart;
            if (lastFrameSize < 0 && backstep > 0)
            {
                done = 0;
                return;
            }
            const int at = bufferPointer - backstep;
            if (backstep != 0)
            {
                const int from = std::clamp (bufferStart + lastFrameSize - backstep, 0, (int) bufferSize - backstep);
                std::memcpy (buffer() + at, bufferSpace[1 - bufferSpaceIndex] + from, (size_t) backstep);
            }
            decoder.reserv = backstep;
            std::memcpy (decoder.reserv_buf, buffer() + at, (size_t) backstep);

            count = frame.lsf != 0 ? 576 : 1152;
            std::memcpy (out + 4, sideBytes, (size_t) sideInfoSize);
            const int data = std::min (dataSize, (int) sizeof (frameBytes) - 4 - sideInfoSize);
            std::memcpy (out + 4 + sideInfoSize, buffer() + bufferPointer, (size_t) data);
            bytes = sideInfoSize + data;
        }

        int givesUp = 0;
        const int made = kf_mp3_decode_known_frame (&decoder, tails, out, 4 + bytes, pcm, &givesUp);
        // Where JUCE's decoder stops part way, the frame gives what it made
        // before; where minimp3 couldn't decode what JUCE's would, silence.
        if (givesUp != 0)
            count = made;
        const int use = std::clamp (made, 0, count);

        if (frame.numChannels == 1)
        {
            std::memcpy (decoded0, pcm, (size_t) use * sizeof (float));
            std::memset (decoded0 + use, 0, (size_t) (count - use) * sizeof (float));
        }
        else
        {
            for (int i = 0; i < use; ++i)
            {
                decoded0[i] = pcm[2 * i];
                decoded1[i] = pcm[2 * i + 1];
            }
            std::memset (decoded0 + use, 0, (size_t) (count - use) * sizeof (float));
            std::memset (decoded1 + use, 0, (size_t) (count - use) * sizeof (float));
        }
        done = count;
    }

    // MP3Stream::seek: back to the nearest fourth frame whose place is
    // known (or onwards a step, to learn one), and a fresh start there.
    bool seek (int frameIndex)
    {
        frameIndex = std::max (0, frameIndex);

        while ((size_t) frameIndex >= frameStreamPositions.size() * storedStartPosInterval)
        {
            int dummy = 0;
            const auto result = decodeNextBlock (false, dummy);
            if (result < 0) return false;
            if (result > 0) break;
        }

        if (frameStreamPositions.empty())
            return false;

        frameIndex = std::min (frameIndex & ~(storedStartPosInterval - 1),
                               (int) (frameStreamPositions.size() - 1) * storedStartPosInterval);

        in.setPosition (frameStreamPositions[(size_t) (frameIndex / storedStartPosInterval)]);
        currentFrameIndex = frameIndex;
        reset();
        return true;
    }
};
} // namespace

std::unique_ptr<Reader> Reader::makeMp3 (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "MP3 file";
    r->codec = std::make_unique<Mp3Codec> (*r, *r->source);
    // As MP3AudioFormat::createReaderFor, but for one thing: a Xing frame
    // with nothing after it, which JUCE opens with no channels (and reading
    // that reader crashes). There's no sound in it, so Kalibre refuses it.
    if (r->lengthInSamples > 0 && r->numChannels > 0) return r;
    return nullptr;
}
} // namespace kf::audio
