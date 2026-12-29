/*
    SoundOnDisk - a sound kept in a file while an export is worked out, not in memory (0246): an
    hour in stereo is 1.4 GB. Raw 32-bit floats, a frame after another, in a file of its own that
    goes when this does. Written from its start to its end, then read from its start as many
    times as it takes.
*/

#pragma once

#include "AudioBuffer.h"
#include "Maths.h"
#include "Streams.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace kal
{

class SoundOnDisk
{
public:
    SoundOnDisk (const kf::File& where, int channelCount) : file (where), channels (channelCount), out (std::make_unique<kf::FileOutputStream> (where)) {}
    ~SoundOnDisk() { out.reset(); in.reset(); file.deleteFile(); }
    SoundOnDisk (const SoundOnDisk&) = delete;
    SoundOnDisk& operator= (const SoundOnDisk&) = delete;

    // False once anything couldn't be written: no room, most often.
    bool ok() const { return good && (out == nullptr || out->openedOk()); }
    std::int64_t frames() const { return written; }

    bool write (const kf::audio::Buffer<float>& b, int from, int count)
    {
        if (! ok() || out == nullptr || count <= 0) return ok();
        line.resize ((size_t) count * (size_t) channels);
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto* x = b.getReadPointer (ch, from);
            for (int i = 0; i < count; ++i) line[(size_t) i * (size_t) channels + (size_t) ch] = x[i];
        }
        good = out->write (line.data(), line.size() * sizeof (float));
        written += count;
        return good;
    }

    // From the start again; the first time, what's written is finished.
    bool rewind()
    {
        if (out != nullptr)
        {
            out.reset();   // closed, its last bytes written: all of them there, or there was no room
            good = good && file.getSize() == written * channels * (std::int64_t) sizeof (float);
        }
        if (good && in == nullptr) in = std::make_unique<kf::FileInputStream> (file);
        return good = good && in->openedOk() && in->setPosition (0);
    }

    // The next `count` frames, into the start of `b`.
    bool read (kf::audio::Buffer<float>& b, int count)
    {
        if (! good || in == nullptr) return false;
        line.resize ((size_t) count * (size_t) channels);
        const int bytes = (int) (line.size() * sizeof (float));
        if (in->read (line.data(), bytes) != bytes) return good = false;
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = b.getWritePointer (ch);
            for (int i = 0; i < count; ++i) x[i] = line[(size_t) i * (size_t) channels + (size_t) ch];
        }
        return true;
    }

private:
    kf::File file;
    int channels;
    std::unique_ptr<kf::FileOutputStream> out;
    std::unique_ptr<kf::FileInputStream> in;
    std::vector<float> line;
    std::int64_t written = 0;
    bool good = true;
};

} // namespace kal
