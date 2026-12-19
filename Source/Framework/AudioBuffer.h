/*
    kf::audio::Buffer - a block of sound, Kalibre's own (stage 6, decision 0199,
    layer 3). docs/framework/audio-buffer.md explains it in full.

    JUCE's AudioBuffer, rule for rule, by the same names: channels of samples
    (float or double), made with room or pointing at someone else's
    (setDataToReferTo, which a copy then shares, as JUCE's); resized keeping
    what's there or not, reusing its room when asked to (the same sums JUCE
    uses decide when); and JUCE's "cleared" mark, which changes what calls do:
    a buffer marked cleared is skipped by clear, applyGain and reverse, adding
    to it copies instead, and asking to write to it unmarks it.

    The sums give the same samples as JUCE's on each system: on the Mac by
    the Mac's own vector maths (vDSP, as JUCE's), elsewhere step by step,
    never fused (as JUCE's SSE); the ramps written as JUCE's, so the
    compiler treats them alike.

    Pure: no JUCE. Nothing allocates but making it, setSize and copying it,
    on the message thread before it plays.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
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
} // namespace vec

// The lowest and highest of some samples (JUCE's Range from findMinMax).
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
    Buffer() noexcept { pointers.assign (1, nullptr); }

    // Room for these, its samples not yet set (use clear()).
    Buffer (int numChannelsToAllocate, int numSamplesToAllocate)
        : numChannels (numChannelsToAllocate), size (numSamplesToAllocate)
    {
        allocateData();
    }

    // Someone else's samples, not copied: theirs to keep alive.
    Buffer (Type* const* dataToReferTo, int numChannelsToUse, int numSamples)
        : Buffer (dataToReferTo, numChannelsToUse, 0, numSamples) {}
    Buffer (Type* const* dataToReferTo, int numChannelsToUse, int startSample, int numSamples)
        : numChannels (numChannelsToUse), size (numSamples)
    {
        referTo (dataToReferTo, startSample);
    }

    // A copy: of the samples if it has its own, sharing them if it points at someone else's.
    Buffer (const Buffer& other)
        : numChannels (other.numChannels), size (other.size), allocatedBytes (other.allocatedBytes)
    {
        if (allocatedBytes == 0) referTo (other.pointers.data(), 0);
        else
        {
            allocateData();
            if (other.isClear) clear();
            else for (int i = 0; i < numChannels; ++i) vec::copy (pointers[(size_t) i], other.pointers[(size_t) i], size);
        }
    }

    Buffer& operator= (const Buffer& other)
    {
        if (this != &other)
        {
            setSize (other.getNumChannels(), other.getNumSamples(), false, false, false);
            if (other.isClear) clear();
            else
            {
                isClear = false;
                for (int i = 0; i < numChannels; ++i) vec::copy (pointers[(size_t) i], other.pointers[(size_t) i], size);
            }
        }
        return *this;
    }

    Buffer (Buffer&& other) noexcept { take (other); }
    Buffer& operator= (Buffer&& other) noexcept { take (other); return *this; }

    int getNumChannels() const noexcept { return numChannels; }
    int getNumSamples() const noexcept { return size; }

    const Type* getReadPointer (int channel) const noexcept { return pointers[(size_t) channel]; }
    const Type* getReadPointer (int channel, int sampleIndex) const noexcept { return pointers[(size_t) channel] + sampleIndex; }
    // Unmarks it cleared: what's written may not be silence.
    Type* getWritePointer (int channel) noexcept { isClear = false; return pointers[(size_t) channel]; }
    Type* getWritePointer (int channel, int sampleIndex) noexcept { isClear = false; return pointers[(size_t) channel] + sampleIndex; }
    const Type* const* getArrayOfReadPointers() const noexcept { return pointers.data(); }
    Type* const* getArrayOfWritePointers() noexcept { isClear = false; return pointers.data(); }

    // JUCE's setSize: keeping what's there (the most of each that fits) or not, reusing its room
    // if asked and it fits; new room is silence if asked (clearExtraSpace) or if it was cleared.
    void setSize (int newNumChannels, int newNumSamples, bool keepExistingContent = false,
                  bool clearExtraSpace = false, bool avoidReallocating = false)
    {
        if (newNumSamples == size && newNumChannels == numChannels) return;
        const auto perChannel = ((std::size_t) newNumSamples + 3) & ~(std::size_t) 3;
        const auto listSize = (((std::size_t) (1 + newNumChannels) * sizeof (Type*)) + 15) & ~(std::size_t) 15;
        const auto newTotalBytes = (std::size_t) newNumChannels * perChannel * sizeof (Type) + listSize + 32;
        if (keepExistingContent)
        {
            if (! (avoidReallocating && newNumChannels <= numChannels && newNumSamples <= size))
            {
                std::unique_ptr<Type[]> fresh (new Type[std::max<std::size_t> (1, (std::size_t) newNumChannels * perChannel)]());
                std::vector<Type*> freshPointers ((std::size_t) newNumChannels + 1, nullptr);
                for (int j = 0; j < newNumChannels; ++j) freshPointers[(size_t) j] = fresh.get() + (std::size_t) j * perChannel;
                if (! isClear)
                    for (int i = 0; i < std::min (numChannels, newNumChannels); ++i)
                        vec::copy (freshPointers[(size_t) i], pointers[(size_t) i], std::min (newNumSamples, size));
                owned = std::move (fresh);
                ownedSamples = std::max<std::size_t> (1, (std::size_t) newNumChannels * perChannel);
                pointers = std::move (freshPointers);
                allocatedBytes = newTotalBytes;
            }
            else pointers[(size_t) newNumChannels] = nullptr;
        }
        else
        {
            if (avoidReallocating && allocatedBytes >= newTotalBytes)
            {
                // Reused as JUCE's is (its byte sum decides, so its choices stay JUCE's), but
                // that sum counts its channel list, kept apart here: fewer, longer channels
                // can need more samples than are held (CI's Mac crashed). Then more, as silence.
                const auto needed = std::max<std::size_t> (1, (std::size_t) newNumChannels * perChannel);
                if (! owned || ownedSamples < needed) { owned.reset (new Type[needed]()); ownedSamples = needed; }
                else if (clearExtraSpace || isClear) std::fill (owned.get(), owned.get() + ownedSamples, Type (0));
            }
            else
            {
                allocatedBytes = newTotalBytes;
                ownedSamples = std::max<std::size_t> (1, (std::size_t) newNumChannels * perChannel);
                owned.reset (new Type[ownedSamples]());
            }
            pointers.assign ((std::size_t) newNumChannels + 1, nullptr);
            for (int i = 0; i < newNumChannels; ++i) pointers[(size_t) i] = owned.get() + (std::size_t) i * perChannel;
        }
        size = newNumSamples;
        numChannels = newNumChannels;
    }

    // Points at someone else's samples from now on (not copied). Unmarks it cleared.
    void setDataToReferTo (Type* const* dataToReferTo, int newNumChannels, int newStartSample, int newNumSamples)
    {
        size = newNumSamples;
        if (newNumChannels <= numChannels)
        {
            numChannels = newNumChannels;
            for (int i = 0; i < numChannels; ++i) pointers[(size_t) i] = dataToReferTo[i] + newStartSample;
            pointers[(size_t) numChannels] = nullptr;
            isClear = false;
        }
        else
        {
            if (allocatedBytes != 0) { allocatedBytes = 0; owned.reset(); ownedSamples = 0; }
            numChannels = newNumChannels;
            referTo (dataToReferTo, newStartSample);
        }
    }
    void setDataToReferTo (Type* const* dataToReferTo, int newNumChannels, int newNumSamples)
    {
        setDataToReferTo (dataToReferTo, newNumChannels, 0, newNumSamples);
    }

    // Another's samples, its size, float to double or back.
    template <typename OtherType>
    void makeCopyOf (const Buffer<OtherType>& other, bool avoidReallocating = false)
    {
        setSize (other.getNumChannels(), other.getNumSamples(), false, false, avoidReallocating);
        if (other.hasBeenCleared()) clear();
        else
        {
            isClear = false;
            for (int c = 0; c < numChannels; ++c)
            {
                auto* dest = pointers[(size_t) c];
                auto* src = other.getReadPointer (c);
                for (int i = 0; i < size; ++i) dest[i] = static_cast<Type> (src[i]);
            }
        }
    }

    // Silence, and marked cleared (nothing done if it already is).
    void clear() noexcept
    {
        if (isClear) return;
        for (int i = 0; i < numChannels; ++i) vec::clear (pointers[(size_t) i], size);
        isClear = true;
    }
    // A stretch of every channel: marked cleared only if that's all of it.
    void clear (int startSample, int numSamples) noexcept
    {
        if (isClear) return;
        for (int i = 0; i < numChannels; ++i) vec::clear (pointers[(size_t) i] + startSample, numSamples);
        isClear = (startSample == 0 && numSamples == size);
    }
    void clear (int channel, int startSample, int numSamples) noexcept
    {
        if (! isClear) vec::clear (pointers[(size_t) channel] + startSample, numSamples);
    }
    bool hasBeenCleared() const noexcept { return isClear; }
    // How many samples its own room holds (0 when it points at someone else's): tests.
    std::size_t samplesHeld() const noexcept { return owned ? ownedSamples : 0; }
    void setNotClear() noexcept { isClear = false; }

    Type getSample (int channel, int sampleIndex) const noexcept { return *(pointers[(size_t) channel] + sampleIndex); }
    void setSample (int destChannel, int destSample, Type newValue) noexcept
    {
        *(pointers[(size_t) destChannel] + destSample) = newValue;
        isClear = false;
    }
    void addSample (int destChannel, int destSample, Type valueToAdd) noexcept
    {
        *(pointers[(size_t) destChannel] + destSample) += valueToAdd;
        isClear = false;
    }

    void applyGain (int channel, int startSample, int numSamples, Type gain) noexcept
    {
        if (isClear) return;
        vec::multiply (pointers[(size_t) channel] + startSample, gain, numSamples);
    }
    void applyGain (int startSample, int numSamples, Type gain) noexcept
    {
        for (int i = 0; i < numChannels; ++i) applyGain (i, startSample, numSamples, gain);
    }
    void applyGain (Type gain) noexcept { applyGain (0, size, gain); }

    // From startGain on the first sample towards endGain, a step a sample (JUCE's sums).
    void applyGainRamp (int channel, int startSample, int numSamples, Type startGain, Type endGain) noexcept
    {
        if (isClear) return;
        const auto increment = (endGain - startGain) / (float) numSamples;
        auto* d = pointers[(size_t) channel] + startSample;
        while (--numSamples >= 0)
        {
            *d++ *= startGain;
            startGain += increment;
        }
    }
    void applyGainRamp (int startSample, int numSamples, Type startGain, Type endGain) noexcept
    {
        for (int i = 0; i < numChannels; ++i) applyGainRamp (i, startSample, numSamples, startGain, endGain);
    }

    // Another's samples added (copied if this is marked cleared), times a gain.
    void addFrom (int destChannel, int destStartSample, const Buffer& source, int sourceChannel,
                  int sourceStartSample, int numSamples, Type gainToApplyToSource = Type (1)) noexcept
    {
        if (numSamples <= 0 || source.isClear) return;
        auto* d = pointers[(size_t) destChannel] + destStartSample;
        auto* s = source.pointers[(size_t) sourceChannel] + sourceStartSample;
        if (isClear) { isClear = false; vec::copyWithMultiply (d, s, gainToApplyToSource, numSamples); }
        else vec::addWithMultiply (d, s, gainToApplyToSource, numSamples);
    }
    void addFrom (int destChannel, int destStartSample, const Type* source, int numSamples,
                  Type gainToApplyToSource = Type (1)) noexcept
    {
        if (numSamples <= 0) return;
        auto* d = pointers[(size_t) destChannel] + destStartSample;
        if (isClear) { isClear = false; vec::copyWithMultiply (d, source, gainToApplyToSource, numSamples); }
        else vec::addWithMultiply (d, source, gainToApplyToSource, numSamples);
    }
    void addFromWithRamp (int destChannel, int destStartSample, const Type* source, int numSamples,
                          Type startGain, Type endGain) noexcept
    {
        if (numSamples <= 0) return;
        isClear = false;
        const auto increment = (endGain - startGain) / (Type) numSamples;
        auto* d = pointers[(size_t) destChannel] + destStartSample;
        while (--numSamples >= 0)
        {
            *d++ += startGain * *source++;
            startGain += increment;
        }
    }

    void copyFrom (int destChannel, int destStartSample, const Buffer& source, int sourceChannel,
                   int sourceStartSample, int numSamples) noexcept
    {
        if (numSamples <= 0) return;
        if (source.isClear)
        {
            if (! isClear) vec::clear (pointers[(size_t) destChannel] + destStartSample, numSamples);
        }
        else
        {
            isClear = false;
            vec::copy (pointers[(size_t) destChannel] + destStartSample, source.pointers[(size_t) sourceChannel] + sourceStartSample, numSamples);
        }
    }
    void copyFrom (int destChannel, int destStartSample, const Type* source, int numSamples) noexcept
    {
        if (numSamples <= 0) return;
        isClear = false;
        vec::copy (pointers[(size_t) destChannel] + destStartSample, source, numSamples);
    }
    void copyFrom (int destChannel, int destStartSample, const Type* source, int numSamples, Type gain) noexcept
    {
        if (numSamples <= 0) return;
        isClear = false;
        vec::copyWithMultiply (pointers[(size_t) destChannel] + destStartSample, source, gain, numSamples);
    }
    void copyFromWithRamp (int destChannel, int destStartSample, const Type* source, int numSamples,
                           Type startGain, Type endGain) noexcept
    {
        if (numSamples <= 0) return;
        isClear = false;
        const auto increment = (endGain - startGain) / (Type) numSamples;
        auto* d = pointers[(size_t) destChannel] + destStartSample;
        while (--numSamples >= 0)
        {
            *d++ = startGain * *source++;
            startGain += increment;
        }
    }

    MinMax<Type> findMinMax (int channel, int startSample, int numSamples) const noexcept
    {
        if (isClear || numSamples <= 0) return {};
        const auto* v = pointers[(size_t) channel] + startSample;
        MinMax<Type> r { v[0], v[0] };
        for (int i = 1; i < numSamples; ++i)
        {
            if (r.end < v[i]) r.end = v[i];
            if (v[i] < r.start) r.start = v[i];
        }
        return r;
    }
    Type getMagnitude (int channel, int startSample, int numSamples) const noexcept
    {
        if (isClear) return Type (0);
        const auto r = findMinMax (channel, startSample, numSamples);
        return std::max ({ r.getStart(), -r.getStart(), r.getEnd(), -r.getEnd() });
    }
    Type getMagnitude (int startSample, int numSamples) const noexcept
    {
        Type mag (0);
        if (isClear) return mag;
        for (int i = 0; i < numChannels; ++i) mag = std::max (mag, getMagnitude (i, startSample, numSamples));
        return mag;
    }
    Type getRMSLevel (int channel, int startSample, int numSamples) const noexcept
    {
        if (numSamples <= 0 || isClear || channel < 0 || channel >= numChannels) return Type (0);
        const auto* data = pointers[(size_t) channel] + startSample;
        double sum = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            auto sample = data[i];
            sum += sample * sample;
        }
        return static_cast<Type> (std::sqrt (sum / numSamples));
    }

    void reverse (int channel, int startSample, int numSamples) const noexcept
    {
        if (isClear) return;
        std::reverse (pointers[(size_t) channel] + startSample, pointers[(size_t) channel] + startSample + numSamples);
    }
    void reverse (int startSample, int numSamples) const noexcept
    {
        if (isClear) return;
        for (int i = 0; i < numChannels; ++i) reverse (i, startSample, numSamples);
    }

    using SampleType = Type;

private:
    template <typename> friend class Buffer;

    int numChannels = 0, size = 0;
    std::size_t allocatedBytes = 0;      // JUCE's sum, so "reuse its room" is decided the same
    std::unique_ptr<Type[]> owned;       // its own samples (none when it points at another's)
    std::size_t ownedSamples = 0;
    std::vector<Type*> pointers;         // a channel's first sample each, then nullptr
    bool isClear = false;

    // Its own room, channel after channel, each exactly `size` long (JUCE's allocateData).
    void allocateData()
    {
        auto listSize = (std::size_t) (numChannels + 1) * sizeof (Type*);
        if (const auto over = listSize % alignof (Type); over != 0) listSize += alignof (Type) - over;
        allocatedBytes = (std::size_t) numChannels * (std::size_t) size * sizeof (Type) + listSize + 32;
        ownedSamples = std::max<std::size_t> (1, (std::size_t) numChannels * (std::size_t) size);
        owned.reset (new Type[ownedSamples]());
        pointers.assign ((std::size_t) numChannels + 1, nullptr);
        for (int i = 0; i < numChannels; ++i) pointers[(size_t) i] = owned.get() + (std::size_t) i * (std::size_t) size;
        isClear = false;
    }

    void referTo (Type* const* dataToReferTo, int offset)
    {
        pointers.assign ((std::size_t) numChannels + 1, nullptr);
        for (int i = 0; i < numChannels; ++i) pointers[(size_t) i] = dataToReferTo[i] + offset;
        isClear = false;
    }

    void take (Buffer& other) noexcept
    {
        if (this == &other) return;
        numChannels = other.numChannels;
        size = other.size;
        allocatedBytes = other.allocatedBytes;
        owned = std::move (other.owned);
        ownedSamples = other.ownedSamples;
        pointers = std::move (other.pointers);
        isClear = other.isClear;
        other.numChannels = 0;
        other.size = 0;
        other.allocatedBytes = 0;
        other.ownedSamples = 0;
        other.pointers.assign (1, nullptr);
    }
};

// The same channels with the same samples (JUCE's operator==).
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
