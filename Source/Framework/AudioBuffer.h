/*
    kf::audio::Buffer - a block of sound, Kalibre's own (stage 6, decision 0199,
    layer 3; written again for Kalibre, decision 0201).
    docs/framework/audio-buffer.md explains it in full.

    Channels of samples (float or double), with room of its own or pointing
    at someone else's (setDataToReferTo; a copy of one that points then
    points there too). Resized keeping what's there or not, reusing its room
    when asked to and when the room it counts is enough. It carries a
    "cleared" mark, which changes what calls do: a buffer marked cleared is
    skipped by clear, applyGain and reverse, adding to it copies instead, and
    asking to write to it takes the mark off.

    The sums give the same samples as the ones kept (Tests/App/References):
    on the Mac by the Mac's own vector maths (vDSP), elsewhere a step at a
    time, a multiply never fused with its add (AudioBuffer.cpp); a ramp a
    gain a sample, its step added after each.

    Nothing allocates but making it, setSize and copying it, on the message
    thread before it plays.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace kf::audio
{

// The vector sums, each system's own way (AudioBuffer.cpp).
namespace vec
{
void clear (float*, int);                                  void clear (double*, int);
void copy (float*, const float*, int);                     void copy (double*, const double*, int);
void add (float*, const float*, int);                      void add (double*, const double*, int);
void multiply (float*, float, int);                        void multiply (double*, double, int);
void copyWithMultiply (float*, const float*, float, int);  void copyWithMultiply (double*, const double*, double, int);
void addWithMultiply (float*, const float*, float, int);   void addWithMultiply (double*, const double*, double, int);
bool allFinite (const float* from, int n) noexcept;                    // none of it infinite or not a number
bool allWithin (const float* from, int n, float most) noexcept;        // and none of it further from nothing than `most` (above 0)
} // namespace vec

// The lowest and highest of some samples.
template <typename Type>
struct MinMax
{
    Type start {}, end {};
    Type getStart() const noexcept { return start; }
    Type getEnd() const noexcept { return end; }
};

template <typename Type>
class Buffer
{
public:
    using SampleType = Type;

    //==============================================================================
    // Making one

    Buffer() noexcept : channels (1, nullptr) {}

    // Room for these, every sample 0 (but not marked cleared: clear() does that).
    Buffer (int numChannels, int numSamples) : channelCount (numChannels), length (numSamples)
    {
        makeExactRoom();
    }

    // Someone else's samples, not copied: theirs to keep alive.
    Buffer (Type* const* others, int numChannels, int numSamples) : Buffer (others, numChannels, 0, numSamples) {}
    Buffer (Type* const* others, int numChannels, int startSample, int numSamples)
        : channelCount (numChannels), length (numSamples)
    {
        pointInto (others, startSample);
    }

    // A copy: of the samples if it has room of its own, pointing where it points if not.
    Buffer (const Buffer& other) : channelCount (other.channelCount), length (other.length), countedBytes (other.countedBytes)
    {
        if (countedBytes == 0)
        {
            pointInto (other.channels.data(), 0);
            return;
        }
        makeExactRoom();
        copySamplesOf (other);
    }

    Buffer& operator= (const Buffer& other)
    {
        if (&other == this) return *this;
        setSize (other.channelCount, other.length, false, false, false);
        copySamplesOf (other);
        return *this;
    }

    Buffer (Buffer&& other) noexcept { takeFrom (other); }
    Buffer& operator= (Buffer&& other) noexcept { takeFrom (other); return *this; }

    // Another's samples and size, float to double or back.
    template <typename OtherType>
    void makeCopyOf (const Buffer<OtherType>& other, bool avoidReallocating = false)
    {
        setSize (other.getNumChannels(), other.getNumSamples(), false, false, avoidReallocating);
        if (other.hasBeenCleared())
        {
            clear();
            return;
        }
        cleared = false;
        for (int c = 0; c < channelCount; ++c)
            std::transform (other.getReadPointer (c), other.getReadPointer (c) + length, at (c),
                            [] (OtherType v) { return static_cast<Type> (v); });
    }

    //==============================================================================
    // Its shape

    int getNumChannels() const noexcept { return channelCount; }
    int getNumSamples() const noexcept { return length; }

    // A new shape. keepExistingContent keeps as much of each channel as fits (new room
    // silence); otherwise its samples are silence. avoidReallocating reuses its room when
    // the room it counts is enough (kept content: when it's no bigger either way).
    void setSize (int newChannels, int newSamples, bool keepExistingContent = false,
                  bool clearExtraSpace = false, bool avoidReallocating = false)
    {
        if (newChannels == channelCount && newSamples == length) return;
        const Room room = roomFor (newChannels, newSamples);

        if (keepExistingContent)
        {
            if (avoidReallocating && newChannels <= channelCount && newSamples <= length)
                channels[(size_t) newChannels] = nullptr;   // the same room, fewer or shorter
            else
            {
                auto fresh = samplesOf (room.samples);
                auto freshChannels = channelsIn (fresh.get(), newChannels, room.stride);
                if (! cleared)
                    for (int c = 0; c < std::min (channelCount, newChannels); ++c)
                        vec::copy (freshChannels[(size_t) c], channels[(size_t) c], std::min (newSamples, length));
                own = std::move (fresh);
                ownSamples = room.samples;
                channels = std::move (freshChannels);
                countedBytes = room.bytes;
            }
        }
        else
        {
            if (avoidReallocating && countedBytes >= room.bytes)
            {
                // Reused by the counted bytes, as before; but they count the list of channels
                // too, which is kept apart here, so fewer, longer channels can need more samples
                // than are held (CI's Mac crashed): then more room, silent.
                if (! own || ownSamples < room.samples)
                {
                    own = samplesOf (room.samples);
                    ownSamples = room.samples;
                }
                else if (clearExtraSpace || cleared)
                    std::fill (own.get(), own.get() + ownSamples, Type (0));
            }
            else
            {
                own = samplesOf (room.samples);
                ownSamples = room.samples;
                countedBytes = room.bytes;
            }
            channels = channelsIn (own.get(), newChannels, room.stride);
        }
        channelCount = newChannels;
        length = newSamples;
    }

    // Points at someone else's samples from now on, not copied. Takes the cleared mark off.
    void setDataToReferTo (Type* const* others, int newChannels, int newStartSample, int newSamples)
    {
        length = newSamples;
        if (newChannels > channelCount)
        {
            if (countedBytes != 0)
            {
                own.reset();
                ownSamples = 0;
                countedBytes = 0;
            }
            channelCount = newChannels;
            pointInto (others, newStartSample);
            return;
        }
        channelCount = newChannels;
        for (int c = 0; c < channelCount; ++c) channels[(size_t) c] = others[c] + newStartSample;
        channels[(size_t) channelCount] = nullptr;
        cleared = false;
    }
    void setDataToReferTo (Type* const* others, int newChannels, int newSamples) { setDataToReferTo (others, newChannels, 0, newSamples); }

    // How many samples its own room holds (0 when it points at someone else's): tests.
    std::size_t samplesHeld() const noexcept { return own ? ownSamples : 0; }

    //==============================================================================
    // Reading and writing

    const Type* getReadPointer (int channel) const noexcept { return channels[(size_t) channel]; }
    const Type* getReadPointer (int channel, int sample) const noexcept { return channels[(size_t) channel] + sample; }
    const Type* const* getArrayOfReadPointers() const noexcept { return channels.data(); }

    // Each takes the cleared mark off: what's written may not be silence.
    Type* getWritePointer (int channel) noexcept { cleared = false; return channels[(size_t) channel]; }
    Type* getWritePointer (int channel, int sample) noexcept { cleared = false; return channels[(size_t) channel] + sample; }
    Type* const* getArrayOfWritePointers() noexcept { cleared = false; return channels.data(); }

    Type getSample (int channel, int sample) const noexcept { return channels[(size_t) channel][sample]; }
    void setSample (int channel, int sample, Type value) noexcept { at (channel)[sample] = value; cleared = false; }
    void addSample (int channel, int sample, Type value) noexcept { at (channel)[sample] += value; cleared = false; }

    //==============================================================================
    // Silence

    bool hasBeenCleared() const noexcept { return cleared; }
    void setNotClear() noexcept { cleared = false; }

    // Silence, marked cleared (nothing to do if it already is).
    void clear() noexcept
    {
        if (cleared) return;
        for (int c = 0; c < channelCount; ++c) vec::clear (at (c), length);
        cleared = true;
    }
    // A stretch of every channel: marked cleared only if that's all of it.
    void clear (int startSample, int numSamples) noexcept
    {
        if (cleared) return;
        for (int c = 0; c < channelCount; ++c) vec::clear (at (c) + startSample, numSamples);
        cleared = startSample == 0 && numSamples == length;
    }
    void clear (int channel, int startSample, int numSamples) noexcept
    {
        if (! cleared) vec::clear (at (channel) + startSample, numSamples);
    }

    //==============================================================================
    // Gain

    void applyGain (int channel, int startSample, int numSamples, Type gain) noexcept
    {
        if (! cleared) vec::multiply (at (channel) + startSample, gain, numSamples);
    }
    void applyGain (int startSample, int numSamples, Type gain) noexcept
    {
        for (int c = 0; c < channelCount; ++c) applyGain (c, startSample, numSamples, gain);
    }
    void applyGain (Type gain) noexcept { applyGain (0, length, gain); }

    // From startGain at the first sample, a step towards endGain each sample after (the step
    // worked out in float, as it always has been).
    void applyGainRamp (int channel, int startSample, int numSamples, Type startGain, Type endGain) noexcept
    {
        if (cleared) return;
        const auto step = (endGain - startGain) / (float) numSamples;
        Type* d = at (channel) + startSample;
        for (Type gain = startGain; numSamples > 0; --numSamples, gain += step) *d++ *= gain;
    }
    void applyGainRamp (int startSample, int numSamples, Type startGain, Type endGain) noexcept
    {
        for (int c = 0; c < channelCount; ++c) applyGainRamp (c, startSample, numSamples, startGain, endGain);
    }

    //==============================================================================
    // Adding and copying

    // Another's samples times a gain, added (or copied, if this one is marked cleared).
    void addFrom (int destChannel, int destStartSample, const Buffer& source, int sourceChannel,
                  int sourceStartSample, int numSamples, Type gain = Type (1)) noexcept
    {
        if (numSamples > 0 && ! source.cleared)
            addOrCopy (at (destChannel) + destStartSample, source.channels[(size_t) sourceChannel] + sourceStartSample, gain, numSamples);
    }
    void addFrom (int destChannel, int destStartSample, const Type* source, int numSamples, Type gain = Type (1)) noexcept
    {
        if (numSamples > 0) addOrCopy (at (destChannel) + destStartSample, source, gain, numSamples);
    }
    void addFromWithRamp (int destChannel, int destStartSample, const Type* source, int numSamples,
                          Type startGain, Type endGain) noexcept
    {
        if (numSamples <= 0) return;
        cleared = false;
        const Type step = (endGain - startGain) / (Type) numSamples;
        Type* d = at (destChannel) + destStartSample;
        for (Type gain = startGain; numSamples > 0; --numSamples, gain += step) *d++ += gain * *source++;
    }

    // A cleared source makes silence here (if this isn't already).
    void copyFrom (int destChannel, int destStartSample, const Buffer& source, int sourceChannel,
                   int sourceStartSample, int numSamples) noexcept
    {
        if (numSamples <= 0) return;
        Type* d = at (destChannel) + destStartSample;
        if (source.cleared)
        {
            if (! cleared) vec::clear (d, numSamples);
            return;
        }
        cleared = false;
        vec::copy (d, source.channels[(size_t) sourceChannel] + sourceStartSample, numSamples);
    }
    void copyFrom (int destChannel, int destStartSample, const Type* source, int numSamples) noexcept
    {
        if (numSamples <= 0) return;
        cleared = false;
        vec::copy (at (destChannel) + destStartSample, source, numSamples);
    }
    void copyFrom (int destChannel, int destStartSample, const Type* source, int numSamples, Type gain) noexcept
    {
        if (numSamples <= 0) return;
        cleared = false;
        vec::copyWithMultiply (at (destChannel) + destStartSample, source, gain, numSamples);
    }
    void copyFromWithRamp (int destChannel, int destStartSample, const Type* source, int numSamples,
                           Type startGain, Type endGain) noexcept
    {
        if (numSamples <= 0) return;
        cleared = false;
        const Type step = (endGain - startGain) / (Type) numSamples;
        Type* d = at (destChannel) + destStartSample;
        for (Type gain = startGain; numSamples > 0; --numSamples, gain += step) *d++ = gain * *source++;
    }

    //==============================================================================
    // Measuring

    // Nothing (0 to 0) for a cleared buffer or no samples.
    MinMax<Type> findMinMax (int channel, int startSample, int numSamples) const noexcept
    {
        if (cleared || numSamples <= 0) return {};
        const Type* v = channels[(size_t) channel] + startSample;
        MinMax<Type> r { v[0], v[0] };
        for (int i = 1; i < numSamples; ++i)
        {
            if (r.end < v[i]) r.end = v[i];
            if (v[i] < r.start) r.start = v[i];
        }
        return r;
    }
    // The furthest from 0, up or down.
    Type getMagnitude (int channel, int startSample, int numSamples) const noexcept
    {
        if (cleared) return Type (0);
        const auto r = findMinMax (channel, startSample, numSamples);
        return std::max ({ r.start, -r.start, r.end, -r.end });
    }
    Type getMagnitude (int startSample, int numSamples) const noexcept
    {
        Type loudest (0);
        if (! cleared)
            for (int c = 0; c < channelCount; ++c) loudest = std::max (loudest, getMagnitude (c, startSample, numSamples));
        return loudest;
    }
    // Each square in the samples' own type, summed at 64 bits (one expression, as it always
    // has been: the compiler may treat a double's multiply and add as one step).
    Type getRMSLevel (int channel, int startSample, int numSamples) const noexcept
    {
        if (numSamples <= 0 || cleared || channel < 0 || channel >= channelCount) return Type (0);
        const Type* v = channels[(size_t) channel] + startSample;
        double sum = 0.0;
        for (int i = 0; i < numSamples; ++i) sum += v[i] * v[i];
        return static_cast<Type> (std::sqrt (sum / numSamples));
    }

    //==============================================================================
    void reverse (int channel, int startSample, int numSamples) const noexcept
    {
        if (cleared) return;
        Type* first = channels[(size_t) channel] + startSample;
        std::reverse (first, first + numSamples);
    }
    void reverse (int startSample, int numSamples) const noexcept
    {
        if (cleared) return;
        for (int c = 0; c < channelCount; ++c) reverse (c, startSample, numSamples);
    }

private:
    template <typename> friend class Buffer;

    // How room is laid out and counted for a new shape: each channel's samples rounded up to
    // a multiple of four; the bytes counted include a list of channels rounded up to 16, and
    // 32 more. The count decides when room is reused, so it stays as it has always been.
    struct Room
    {
        std::size_t stride, samples, bytes;
    };
    static Room roomFor (int numChannels, int numSamples)
    {
        const std::size_t stride = ((std::size_t) numSamples + 3) / 4 * 4;
        const std::size_t list = ((std::size_t) (numChannels + 1) * sizeof (Type*) + 15) / 16 * 16;
        return { stride, std::max<std::size_t> (1, (std::size_t) numChannels * stride),
                 (std::size_t) numChannels * stride * sizeof (Type) + list + 32 };
    }

    static std::unique_ptr<Type[]> samplesOf (std::size_t n) { return std::unique_ptr<Type[]> (new Type[n]()); }

    // Each channel's first sample, `stride` apart, then a null.
    static std::vector<Type*> channelsIn (Type* base, int numChannels, std::size_t stride)
    {
        std::vector<Type*> list ((std::size_t) numChannels + 1, nullptr);
        for (int c = 0; c < numChannels; ++c) list[(size_t) c] = base + (std::size_t) c * stride;
        return list;
    }

    Type* at (int channel) const noexcept { return channels[(size_t) channel]; }

    // Room of its own for its shape, each channel exactly its length (as it's first made).
    void makeExactRoom()
    {
        std::size_t list = (std::size_t) (channelCount + 1) * sizeof (Type*);
        list = (list + alignof (Type) - 1) / alignof (Type) * alignof (Type);
        countedBytes = (std::size_t) channelCount * (std::size_t) length * sizeof (Type) + list + 32;
        ownSamples = std::max<std::size_t> (1, (std::size_t) channelCount * (std::size_t) length);
        own = samplesOf (ownSamples);
        channels = channelsIn (own.get(), channelCount, (std::size_t) length);
        cleared = false;
    }

    void pointInto (Type* const* others, int offset)
    {
        channels.assign ((std::size_t) channelCount + 1, nullptr);
        for (int c = 0; c < channelCount; ++c) channels[(size_t) c] = others[c] + offset;
        cleared = false;
    }

    // The same shape already: its samples, or its silence.
    void copySamplesOf (const Buffer& other)
    {
        if (other.cleared)
        {
            clear();
            return;
        }
        cleared = false;
        for (int c = 0; c < channelCount; ++c) vec::copy (at (c), other.at (c), length);
    }

    void addOrCopy (Type* d, const Type* s, Type gain, int n) noexcept
    {
        if (cleared)
        {
            cleared = false;
            vec::copyWithMultiply (d, s, gain, n);
        }
        else
            vec::addWithMultiply (d, s, gain, n);
    }

    void takeFrom (Buffer& other) noexcept
    {
        if (&other == this) return;
        channelCount = std::exchange (other.channelCount, 0);
        length = std::exchange (other.length, 0);
        countedBytes = std::exchange (other.countedBytes, 0);
        ownSamples = std::exchange (other.ownSamples, 0);
        own = std::move (other.own);
        channels = std::move (other.channels);
        other.channels.assign (1, nullptr);
        cleared = other.cleared;
    }

    int channelCount = 0, length = 0;
    std::size_t countedBytes = 0;     // the room it counts (0 when it points at another's)
    std::unique_ptr<Type[]> own;      // its own samples
    std::size_t ownSamples = 0;
    std::vector<Type*> channels;      // each channel's first sample, then a null
    bool cleared = false;
};

// The same channels with the same samples.
template <typename Type>
bool operator== (const Buffer<Type>& a, const Buffer<Type>& b)
{
    if (a.getNumChannels() != b.getNumChannels()) return false;
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (! std::equal (a.getReadPointer (c), a.getReadPointer (c) + a.getNumSamples(),
                          b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples()))
            return false;
    return true;
}
template <typename Type>
bool operator!= (const Buffer<Type>& a, const Buffer<Type>& b) { return ! (a == b); }

} // namespace kf::audio
