/*
    kf::audio - MP3 by Kalibre's own reader (decision 0195, layer 5, its second half;
    written again for Kalibre, 0201). Used on Linux, and on Windows before Windows Media.

    How the frames are found decides a file's length and where every sample lands, so
    they're found as Kalibre always has found them: the ID3 tag stepped over, up to
    32 KB searched for each next header, a Xing or Info frame read for the length (the
    file's size used without one), a seek going back to a frame whose place is known,
    one every four, and starting afresh there (the first frame after that giving
    nothing), and a silent block at the end. Each frame is decoded by minimp3
    (codecs/KfMp3.c, which says where it's been changed to agree with the decoder
    Kalibre used before): the two agree to within the last bits of a float (proved by
    Tests/App/TestOwnAudioFiles.cpp against the kept answers). Layer 1's samples are
    read whole, where the old decoder dropped the lowest bits of those longer than 9.

    Built only in the app's build (cmake/App.cmake), where minimp3 is.
*/

#include "AudioFormats.h"
#include "AudioSource.h"
#include "Maths.h"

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
// The file seen 8 KB at a time: a place that may go past the end, reads that stop
// there (a byte read past it is 0), and steps over bytes that stop there too.
struct Window
{
    explicit Window (Reader::Source& s) : source (s), bytes (8192) {}

    long long total() const noexcept { return source.total; }
    bool exhausted() const noexcept { return position >= source.total; }
    void setPosition (long long p) noexcept { position = std::max<long long> (0, p); }

    int read (unsigned char* into, int n)
    {
        int done = 0;
        while (done < n && position < total())
        {
            if (position < start || position >= end) load (position);
            if (position >= end) break;
            const auto k = (int) std::min<long long> (n - done, end - position);
            std::memcpy (into + done, bytes.data() + (position - start), (size_t) k);
            done += k;
            position += k;
        }
        return done;
    }

    unsigned char readByte()
    {
        if (position >= start && position < end) return bytes[(size_t) (position++ - start)];
        unsigned char b = 0;
        read (&b, 1);
        return b;
    }

    // Four bytes, little-endian; 0 unless all four are there.
    uint32_t readIntLE()
    {
        unsigned char b[4];
        if (read (b, 4) != 4) return 0;
        return (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 | (uint32_t) b[3] << 24;
    }

    void skip (long long n)
    {
        if (n > 0 && position < total()) position = std::min (position + n, total());
    }

    Reader::Source& source;
    long long position = 0;

private:
    void load (long long at)
    {
        start = at;
        const auto want = (int) std::min<long long> ((long long) bytes.size(), total() - at);
        end = at + std::max (0, want > 0 ? source.readAt (at, bytes.data(), want) : 0);
    }

    std::vector<unsigned char> bytes;
    long long start = 0, end = 0;
};

// What a frame's header says. MPEG 2.5 is any version without bit 20 (the reserved one
// too); a free-format frame (bitrate 0) is refused.
struct Header
{
    int layer = 0, frameSize = 0, numChannels = 0, lsf = 0;   // lsf: MPEG 2 or 2.5's half rates
    bool mpeg25 = false, crc = false;
    int bitrateIndex = 0, rateIndex = 0, padding = 0, mode = 0;

    int frequency() const noexcept
    {
        static constexpr int rates[] = { 44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000 };
        return rates[std::clamp (rateIndex, 0, 8)];
    }

    bool parse (uint32_t h) noexcept
    {
        mpeg25 = (h & 1u << 20) == 0;
        lsf = mpeg25 || (h & 1u << 19) == 0 ? 1 : 0;
        layer = (int) (4 - (h >> 17 & 3));
        rateIndex = (int) (h >> 10 & 3) + (mpeg25 ? 6 : lsf * 3);
        crc = (h >> 16 & 1) == 0;
        bitrateIndex = (int) (h >> 12 & 15);
        padding = (int) (h >> 9 & 1);
        mode = (int) (h >> 6 & 3);
        numChannels = mode == 3 ? 1 : 2;
        if (bitrateIndex == 0 || rateIndex > 8)
        {
            frameSize = 0;
            return false;
        }
        // Each layer's bitrates in kbps, MPEG 1's then MPEG 2's.
        static constexpr int kbps[2][3][16] =
        {
            { { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 },
              { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },
              { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 } },
            { { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 },
              { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },
              { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 } }
        };
        // The frame's bytes after its 4-byte header (layer 1 in 4-byte slots).
        if (layer == 1) frameSize = ((kbps[lsf][0][bitrateIndex] * 12000) / frequency() + padding) * 4 - 4;
        else if (layer == 2) frameSize = (kbps[lsf][1][bitrateIndex] * 144000) / frequency() + (padding - 4);
        else if (layer == 3) frameSize = (kbps[lsf][2][bitrateIndex] * 144000) / (frequency() << lsf) + (padding - 4);
        return true;
    }
};

// Whether four bytes can be a frame's header: the sync bits, a layer (the same as the
// last frame's once there is one), a bitrate and a rate that exist, an emphasis that does.
bool canBeHeader (uint32_t h, int lastLayer) noexcept
{
    const auto layer = (int) (4 - (h >> 17 & 3));
    return (h & 0xffe00000) == 0xffe00000 && layer != 4 && (lastLayer <= 0 || layer == lastLayer)
        && (h >> 12 & 15) != 15 && (h >> 10 & 3) != 3 && (h & 3) != 2;
}

uint32_t be32 (const unsigned char* p) { return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3]; }

// A Xing or Info frame (layer 3 only): its count of frames, and how far to step over it.
struct XingFrame
{
    unsigned int frames = 0;
    int size = 0;

    bool read (const unsigned char* d) noexcept
    {
        if ((d[1] >> 1 & 3) != 1) return false;
        const int mpeg1 = d[1] >> 3 & 1, rateIndex = d[2] >> 2 & 3, mode = d[3] >> 6 & 3;
        static constexpr short kbps[3][16] =
        {
            { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, -1 },
            { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, -1 },
            { 0, 8, 16, 24, 32, 40, 48, 56, 64, -1, -1, -1, -1, -1, -1, -1 },
        };
        static constexpr int rates[3][4] = { { 22050, 24000, 16000, -1 }, { 44100, 48000, 32000, -1 }, { 11025, 12000, 8000, -1 } };
        const int bitrate = kbps[mpeg1][d[2] >> 4 & 15];
        const int rate = (d[1] >> 4) == 0xe ? rates[2][rateIndex] : rates[mpeg1][rateIndex];
        // Past the header and the side information.
        d += mpeg1 != 0 ? (mode != 3 ? 32 + 4 : 17 + 4) : (mode != 3 ? 17 + 4 : 9 + 4);
        if (std::memcmp (d, "Xing", 4) != 0 && std::memcmp (d, "Info", 4) != 0) return false;
        const auto flags = be32 (d + 4);
        if ((flags & 1) != 0) frames = be32 (d + 8);
        size = ((mpeg1 + 1) * 72000 * bitrate) / rate;
        return true;
    }
};

struct Mp3Codec final : Reader::Codec
{
    Mp3Codec (Reader& r, Reader::Source& s) : reader (r), in (s)
    {
        startAfresh();
        skipId3();
        const auto streamStart = in.position;
        if (! nextBlock()) return;
        reader.bitsPerSample = 32;
        reader.usesFloatingPointData = true;
        reader.sampleRate = header.frequency();
        reader.numChannels = (unsigned int) header.numChannels;
        reader.lengthInSamples = lengthFrom (streamStart);
        // Room for every fourth frame's place, so reading doesn't grow it.
        knownPlaces.reserve ((size_t) (in.total() / (4 * std::max (24, header.frameSize + 4)) + 64));
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (position != startSample) moveTo (startSample);
        while (numSamples > 0)
        {
            if (decodedEnd <= decodedStart && ! nextBlock())
            {
                for (int i = numDest; --i >= 0;)
                    if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (float));
                return false;
            }
            const int n = std::min (decodedEnd - decodedStart, numSamples);
            if (dest[0] != nullptr) std::memcpy (dest[0] + startOffset, left + decodedStart, (size_t) n * sizeof (float));
            if (numDest > 1 && dest[1] != nullptr)
                std::memcpy (dest[1] + startOffset, (reader.numChannels < 2 ? left : right) + decodedStart, (size_t) n * sizeof (float));
            startOffset += n;
            decodedStart += n;
            position += n;
            numSamples -= n;
        }
        return true;
    }

private:
    enum { samplesAFrame = 1152, placeEvery = 4 };

    // A seek: back to a frame whose place is known, then blocks decoded and passed over
    // up to the sample. Silence if it can't.
    void moveTo (long long sample)
    {
        if (! seekToFrame ((int) (sample / samplesAFrame - 1)))
        {
            position = -1;
            silentBlock();
            return;
        }
        decodedStart = decodedEnd = 0;
        for (auto toSkip = (int) (sample - (long long) frameIndex * samplesAFrame); toSkip > 0;)
        {
            if (! nextBlock())
            {
                silentBlock();
                break;
            }
            const int ready = decodedEnd - decodedStart;
            if (ready > toSkip)
            {
                decodedStart += toSkip;
                break;
            }
            toSkip -= ready;
        }
        position = sample;
    }

    void startAfresh() noexcept
    {
        headerRead = sideRead = dataRead = false;
        lastFrameSize = -1;
        resync = true;
        frameSize = sideSize = dataSize = 0;
        half = 0;
        at = dataAt;
        std::memset (halves, 0, sizeof (halves));
        std::memset (&decoder, 0, sizeof (decoder));
        std::memset (overlap, 0, sizeof (overlap));
    }

    void silentBlock() noexcept
    {
        std::memset (left, 0, sizeof (left));
        std::memset (right, 0, sizeof (right));
        decodedStart = 0;
        decodedEnd = samplesAFrame;
    }

    // The next block of samples: up to ten steps until one decodes a frame or the stream
    // ends; a step that gives nothing at the very end gives a silent block instead.
    bool nextBlock()
    {
        for (int tries = 10; --tries >= 0;)
        {
            int made = 0;
            const int result = step (true, made);
            if (result > 0 && in.exhausted())
            {
                silentBlock();
                return true;
            }
            if (result <= 0)
            {
                decodedStart = 0;
                decodedEnd = made;
                return result == 0;
            }
        }
        return false;
    }

    // An ID3v2 tag at the start, stepped over by the length it gives.
    void skipId3()
    {
        const auto before = in.position;
        if ((in.readIntLE() & 0xffffff) == 0x334449)   // "ID3"
        {
            unsigned char b[6];
            if (in.read (b, 6) == 6 && b[0] != 0xff && ((b[2] | b[3] | b[4] | b[5]) & 0x80) == 0)
            {
                in.skip ((uint32_t) b[2] << 21 | (uint32_t) b[3] << 14 | (uint32_t) b[4] << 7 | (uint32_t) b[5]);
                return;
            }
        }
        in.setPosition (before);
    }

    // The Xing frame's count of frames, or one worked out from the file's size (a 128 kbps
    // 44.1 kHz stream's frames averaging 417.95918 bytes).
    long long lengthFrom (long long streamStart)
    {
        long long frames = framesSaid;
        if (frames <= 0 && in.total() > 0)
        {
            const int bytesPerFrame = header.frameSize + 4;
            const auto streamBytes = in.total() - streamStart;
            frames = bytesPerFrame == 417 || bytesPerFrame == 418 ? kf::roundToInt ((double) streamBytes / 417.95918)
                                                                 : streamBytes / bytesPerFrame;
        }
        return frames * samplesAFrame;
    }

    // How far on the next header is (up to 32 KB), or -1; the place stays where it was.
    // Every fourth frame's place is kept for seeking.
    int findNextHeader()
    {
        const auto before = in.position;
        int offset = -3;
        for (uint32_t h = 0;; ++offset)
        {
            if (in.exhausted() || in.position > before + 32768)
            {
                offset = -1;
                break;
            }
            h = h << 8 | in.readByte();
            if (offset >= 0 && canBeHeader (h, header.layer)) break;
        }
        if (offset >= 0)
        {
            if ((frameIndex & (placeEvery - 1)) == 0)
            {
                const auto index = (size_t) (frameIndex / placeEvery);
                if (index < knownPlaces.size()) knownPlaces[index] = before + offset;
                else knownPlaces.push_back (before + offset);
            }
            ++frameIndex;
        }
        in.setPosition (before);
        return offset;
    }

    // A Xing frame `offset` on: its count kept and the frame stepped over, or the place
    // left as it was.
    bool readXing (int offset)
    {
        const auto before = in.position;
        in.setPosition (before + offset);
        unsigned char bytes[194] {};
        in.read (bytes, (int) sizeof (bytes));
        if (! xing.read (bytes))
        {
            in.setPosition (before);
            return false;
        }
        framesSaid = (int) xing.frames;
        in.setPosition (before + offset + std::max (xing.size, 1));
        return true;
    }

    // One step through the stream: a header, its side information and data (decoded when
    // asked), then the frame's last bytes. Each call goes on from where the last stopped.
    enum { atEnd = -1, decoded = 0, nothingToHear = 1, carryOn = 2 };

    int step (bool decode, int& made)
    {
        if (! headerRead)
            if (const int r = readHeader(); r != carryOn) return r;
        if (! sideRead) readSide();
        if (! dataRead)
        {
            in.read (here() + at, dataSize);
            if (decode) decodeFrame (made);
            at = dataAt + sideSize + dataSize;
            dataRead = true;
            return decoded;
        }
        readRestOfFrame();
        return nothingToHear;
    }

    int readHeader()
    {
        auto offset = findNextHeader();
        if (lastFrameSize == -1 || resync)
        {
            resync = false;
            if (readXing (std::max (0, offset))) return nothingToHear;
        }
        if (offset < 0) return atEnd;
        if (offset > 0)
        {
            // What's between two frames joins the one before (up to 2880 bytes of it).
            resync = true;
            auto kept = at - dataAt;
            if (kept > 2880)
            {
                kept = 0;
                at = dataAt;
            }
            if (const auto toSkip = kept + offset - 2880; toSkip > 0)
            {
                in.skip (toSkip);
                offset -= toSkip;
            }
            in.read (here() + at, offset);
            lastFrameSize += offset;
        }
        const auto h = in.read (headerBytes, 4) == 4 ? be32 (headerBytes) : 0u;
        if (! header.parse (h)) return atEnd;
        headerRead = true;
        frameSize = header.frameSize;
        sideSize = (header.lsf != 0 ? (header.numChannels == 1 ? 9 : 17) : (header.numChannels == 1 ? 17 : 32)) + (header.crc ? 2 : 0);
        half = 1 - half;
        at = dataAt;
        return lastFrameSize < 0 ? nothingToHear : carryOn;
    }

    void readSide()
    {
        if (header.layer == 3)
        {
            in.read (here() + at, sideSize);
            std::memcpy (sideBytes, here() + at, (size_t) sideSize);
            at += sideSize;
            dataSize = std::min ((std::max (0, layer3DataBits()) + 7) / 8, header.frameSize - sideSize);
        }
        else
        {
            dataSize = header.frameSize;
            sideSize = 0;
        }
        sideRead = true;
    }

    // The frame's bytes after its data (at most 512 of them kept), for the next frame's
    // reservoir; then ready for the next header.
    void readRestOfFrame()
    {
        if (auto bytes = frameSize - (sideSize + dataSize); bytes > 0)
        {
            if (const auto toSkip = bytes - 512; toSkip > 0)
            {
                in.skip (toSkip);
                bytes -= toSkip;
                frameSize -= toSkip;
            }
            in.read (here() + at, bytes);
            at += bytes;
        }
        lastFrameSize = frameSize;
        frameSize = 0;
        headerRead = sideRead = dataRead = false;
    }

    // From a layer 3 frame's side information: where its data starts behind it
    // (mainDataStart), and how many bits its granules take past that.
    int layer3DataBits() noexcept
    {
        int bit = header.crc ? 16 : 0;
        const auto take = [this, &bit] (int n)
        {
            uint32_t v = 0;
            for (int i = 0; i < n; ++i, ++bit) v = v << 1 | (sideBytes[bit >> 3] >> (7 - (bit & 7)) & 1u);
            return (int) v;
        };
        const int channels = header.numChannels;
        int bits = 0;
        if (header.lsf == 0)
        {
            mainDataStart = take (9);
            bit += (channels == 1 ? 5 : 3) + 4 * channels;   // private bits, scale factor sharing
            for (int granule = 0; granule < 2; ++granule)
                for (int c = 0; c < channels; ++c)
                {
                    bits += take (12);
                    bit += 59 - 12;
                }
        }
        else
        {
            mainDataStart = take (8);
            bit += channels == 1 ? 1 : 2;
            for (int c = 0; c < channels; ++c)
            {
                bits += take (12);
                bit += 63 - 12;
            }
        }
        return bits - 8 * mainDataStart;
    }

    // One frame decoded by minimp3: as many samples as the frame makes, from the same bits.
    void decodeFrame (int& made)
    {
        unsigned char* const out = frameBytes;
        std::memcpy (out, headerBytes, 4);
        // minimp3 knows MPEG 2.5 only at layer 3; layers 1 and 2 of it decode as MPEG 2's
        // (the same tables; only the rate differs), so that's what it's told.
        if (header.mpeg25) out[1] = (unsigned char) ((out[1] & ~0x18) | (header.layer == 3 ? 0x00 : 0x10));
        // The mode extension means something only in joint stereo; minimp3 would take
        // intensity stereo from it in any mode (a dual-channel frame, a false header's).
        if ((out[3] & 0xc0) != 0x40) out[3] = (unsigned char) (out[3] & ~0x30);

        int count = 0, bytes = 0;
        if (header.layer != 3)
        {
            // The frame and all the buffer holds after it: a frame whose allocations ask for
            // more bits than it has (a false header, damaged data) reads on into the bytes
            // after it, stale ones too.
            count = header.layer == 1 ? 384 : samplesAFrame;
            bytes = std::min ((int) halfSize - (int) dataAt, (int) sizeof (frameBytes) - 4);
            std::memcpy (out + 4, here() + dataAt, (size_t) bytes);
        }
        else
        {
            // The frame before's last bytes put just ahead of this one's data (its bit
            // reservoir); none to reach back to after a fresh start, so nothing.
            const int back = mainDataStart;
            if (lastFrameSize < 0 && back > 0)
            {
                made = 0;
                return;
            }
            const int from = at - back;
            if (back != 0)
            {
                const int was = std::clamp (dataAt + lastFrameSize - back, 0, (int) halfSize - back);
                std::memcpy (here() + from, halves[1 - half] + was, (size_t) back);
            }
            decoder.reserv = back;
            std::memcpy (decoder.reserv_buf, here() + from, (size_t) back);
            count = header.lsf != 0 ? 576 : samplesAFrame;
            std::memcpy (out + 4, sideBytes, (size_t) sideSize);
            const int data = std::min (dataSize, (int) sizeof (frameBytes) - 4 - sideSize);
            std::memcpy (out + 4 + sideSize, here() + at, (size_t) data);
            bytes = sideSize + data;
        }

        int stopped = 0;
        const int got = kf_mp3_decode_known_frame (&decoder, overlap, out, 4 + bytes, pcm, &stopped);
        // Stopped part way: the frame gives what was made before. What minimp3 couldn't
        // decode is silence.
        if (stopped != 0) count = got;
        const int use = std::clamp (got, 0, count);
        if (header.numChannels == 1)
        {
            std::memcpy (left, pcm, (size_t) use * sizeof (float));
        }
        else
        {
            for (int i = 0; i < use; ++i)
            {
                left[i] = pcm[2 * i];
                right[i] = pcm[2 * i + 1];
            }
            std::memset (right + use, 0, (size_t) (count - use) * sizeof (float));
        }
        std::memset (left + use, 0, (size_t) (count - use) * sizeof (float));
        made = count;
    }

    // Back to the nearest fourth frame at or before this one whose place is known
    // (stepping on to learn places first, where none is known that far), and a fresh
    // start there.
    bool seekToFrame (int index)
    {
        index = std::max (0, index);
        while ((size_t) index >= knownPlaces.size() * placeEvery)
        {
            int ignored = 0;
            const auto result = step (false, ignored);
            if (result < 0) return false;
            if (result > 0) break;
        }
        if (knownPlaces.empty()) return false;
        index = std::min (index & ~(placeEvery - 1), (int) (knownPlaces.size() - 1) * placeEvery);
        in.setPosition (knownPlaces[(size_t) (index / placeEvery)]);
        frameIndex = index;
        startAfresh();
        return true;
    }

    Reader& reader;
    Window in;
    Header header;
    XingFrame xing;
    int framesSaid = 0, frameIndex = 0;

    // Where the stream's steps are.
    bool headerRead = false, sideRead = false, dataRead = false, resync = true;
    int sideSize = 0, dataSize = 0, frameSize = 0, lastFrameSize = -1, mainDataStart = 0;

    // Two halves taking turns, a frame each: its side information and data from dataAt,
    // the frame before's last bytes copied in just ahead (its bit reservoir), and what a
    // short read leaves behind. minimp3 is given the very bits Kalibre has always read.
    enum { dataAt = 512, halfSize = 2880 + 1024 };
    unsigned char halves[2][halfSize] {};
    int half = 0, at = dataAt;
    unsigned char headerBytes[4] {}, sideBytes[40] {};
    unsigned char* here() noexcept { return halves[half]; }
    std::vector<long long> knownPlaces;   // every fourth frame's place in the file

    // The samples decoded.
    long long position = 0;
    float left[samplesAFrame] {}, right[samplesAFrame] {};
    int decodedStart = 0, decodedEnd = 0;

    // minimp3's.
    mp3dec_t decoder {};
    float overlap[2 * 576] {};   // each channel's windowed overlap (KfMp3.h)
    float pcm[MINIMP3_MAX_SAMPLES_PER_FRAME] {};
    unsigned char frameBytes[4096] {};
};
} // namespace

std::unique_ptr<Reader> Reader::makeMp3 (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "MP3 file";
    r->codec = std::make_unique<Mp3Codec> (*r, *r->source);
    // A file with no sound in it (a Xing frame and nothing after) is refused.
    if (r->lengthInSamples > 0 && r->numChannels > 0) return r;
    return nullptr;
}
} // namespace kf::audio
