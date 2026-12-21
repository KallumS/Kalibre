// kf::coreaudio: see CoreAudio.h and docs/framework/coreaudio.md.
#include "CoreAudio.h"

#if defined(__APPLE__)

#include <CoreAudio/CoreAudio.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <signal.h>
#include <unistd.h>

namespace kf::coreaudio
{

namespace
{
AudioObjectPropertyAddress address (AudioObjectPropertySelector s, AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal,
                                    AudioObjectPropertyElement element = kAudioObjectPropertyElementMain)
{
    return { s, scope, element };
}

template <typename T>
bool get (AudioObjectID id, const AudioObjectPropertyAddress& a, T& out)
{
    UInt32 size = sizeof (T);
    return AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, &out) == noErr && size == sizeof (T);
}

template <typename T>
std::vector<T> getArray (AudioObjectID id, const AudioObjectPropertyAddress& a)
{
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize (id, &a, 0, nullptr, &size) != noErr || size == 0) return {};
    std::vector<T> v (size / sizeof (T));
    if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, v.data()) != noErr) return {};
    v.resize (size / sizeof (T));
    return v;
}

std::string toString (CFStringRef s)
{
    if (s == nullptr) return {};
    const CFIndex length = CFStringGetLength (s);
    std::string out ((size_t) CFStringGetMaximumSizeForEncoding (length, kCFStringEncodingUTF8) + 1, '\0');
    if (! CFStringGetCString (s, out.data(), (CFIndex) out.size(), kCFStringEncodingUTF8)) return {};
    out.resize (std::char_traits<char>::length (out.c_str()));
    return out;
}

std::string getString (AudioObjectID id, const AudioObjectPropertyAddress& a)
{
    CFStringRef s = nullptr;
    UInt32 size = sizeof (s);
    if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, &s) != noErr || s == nullptr) return {};
    auto out = toString (s);
    CFRelease (s);
    return out;
}

AudioObjectPropertyScope scopeOf (bool input) { return input ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput; }

// Channels in each of a direction's streams, in order.
std::vector<int> streamChannels (AudioObjectID id, bool input)
{
    const auto a = address (kAudioDevicePropertyStreamConfiguration, scopeOf (input));
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize (id, &a, 0, nullptr, &size) != noErr || size == 0) return {};
    std::vector<std::uint8_t> bytes (size);
    auto* list = reinterpret_cast<AudioBufferList*> (bytes.data());
    if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, list) != noErr) return {};
    std::vector<int> out;
    for (UInt32 b = 0; b < list->mNumberBuffers; ++b) out.push_back ((int) list->mBuffers[b].mNumberChannels);
    return out;
}

int channels (AudioObjectID id, bool input)
{
    int n = 0;
    for (int c : streamChannels (id, input)) n += c;
    return n;
}

// JUCE's list of common rates: 8,000, 11,025 and 12,000, doubled up to 768,000.
std::vector<double> commonRates()
{
    std::vector<double> r;
    for (double base : { 8000.0, 11025.0, 12000.0 })
        for (double x = base; x <= 768000.0; x *= 2) r.push_back (x);
    std::sort (r.begin(), r.end());
    return r;
}

std::vector<double> ratesOf (AudioObjectID id)
{
    std::vector<double> out;
    auto add = [&] (double r) { if (std::find (out.begin(), out.end(), r) == out.end()) out.push_back (r); };
    for (const auto& range : getArray<AudioValueRange> (id, address (kAudioDevicePropertyAvailableNominalSampleRates)))
    {
        if (range.mMinimum == range.mMaximum && range.mMinimum > 0.0) { add (range.mMinimum); continue; }
        for (double r : commonRates())
            if (r >= range.mMinimum && r <= range.mMaximum) add (r);
    }
    return out;
}

int nextPowerOfTwo (int n)
{
    int p = 1;
    while (p < n) p *= 2;
    return p;
}

std::vector<int> sizesIn (int lo, int hi)
{
    std::vector<int> sizes;
    for (int s = nextPowerOfTwo (lo); s <= hi && s > 0; s = nextPowerOfTwo (s + 1)) sizes.push_back (s);
    if (sizes.empty() && lo > 0) sizes.push_back (lo);
    return sizes;
}

AudioValueRange bufferRangeOf (AudioObjectID id)
{
    AudioValueRange range {};
    get (id, address (kAudioDevicePropertyBufferFrameSizeRange), range);
    return range;
}

std::vector<int> bufferSizesOf (AudioObjectID id)
{
    const auto range = bufferRangeOf (id);
    return sizesIn ((int) std::lround (range.mMinimum), (int) std::lround (range.mMaximum));
}

// As JUCE names a channel: its own name, or "Input 3" / "Output 3"; and in an
// aggregate device (not stacked), the sub-device it belongs to after it.
std::vector<std::string> channelNames (AudioObjectID id, bool input)
{
    const int n = channels (id, input);
    std::vector<std::pair<std::string, int>> subDevices;   // name, channels left
    AudioClassID cls = 0;
    if (get (id, address (kAudioObjectPropertyClass), cls) && cls == kAudioAggregateDeviceClassID)
    {
        bool stacked = false;
        CFDictionaryRef composition = nullptr;
        UInt32 size = sizeof (composition);
        const auto ca = address (kAudioAggregateDevicePropertyComposition);
        if (AudioObjectGetPropertyData (id, &ca, 0, nullptr, &size, &composition) == noErr && composition != nullptr)
        {
            if (auto* v = (CFNumberRef) CFDictionaryGetValue (composition, CFSTR (kAudioAggregateDeviceIsStackedKey)))
            {
                int x = 0;
                CFNumberGetValue (v, kCFNumberIntType, &x);
                stacked = x != 0;
            }
            CFRelease (composition);
        }
        if (! stacked)
            for (auto sub : getArray<AudioObjectID> (id, address (kAudioAggregateDevicePropertyActiveSubDeviceList)))
                subDevices.push_back ({ getString (sub, address (kAudioObjectPropertyName)), channels (sub, input) });
    }
    std::vector<std::string> names;
    size_t sub = 0;
    for (int i = 0; i < n; ++i)
    {
        auto name = getString (id, address (kAudioObjectPropertyElementName, scopeOf (input), (UInt32) (i + 1)));
        if (name.empty()) name = std::string (input ? "Input " : "Output ") + std::to_string (i + 1);
        while (sub < subDevices.size() && subDevices[sub].second == 0) ++sub;
        if (sub < subDevices.size())
        {
            --subDevices[sub].second;
            if (! subDevices[sub].first.empty()) name += " (" + subDevices[sub].first + ")";
        }
        names.push_back (name);
    }
    return names;
}

std::uint32_t defaultDevice (bool input)
{
    AudioObjectID id = 0;
    get (kAudioObjectSystemObject, address (input ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice), id);
    return id;
}

int latencyOf (AudioObjectID id, bool input)
{
    const auto scope = scopeOf (input);
    UInt32 latency = 0, safety = 0, buffer = 0, streamLatency = 0;
    get (id, address (kAudioDevicePropertyLatency, scope), latency);
    get (id, address (kAudioDevicePropertySafetyOffset, scope), safety);
    get (id, address (kAudioDevicePropertyBufferFrameSize), buffer);
    const auto streams = getArray<AudioStreamID> (id, address (kAudioDevicePropertyStreams, scope));
    if (! streams.empty()) get (streams.front(), address (kAudioStreamPropertyLatency), streamLatency);
    return (int) (latency + safety + buffer + streamLatency);
}
// A property of a CoreAudio object, watched until the handle goes.
struct Watch
{
    AudioObjectID object;
    AudioObjectPropertyAddress what;
    std::function<void()> changed;

    Watch (AudioObjectID o, AudioObjectPropertySelector s, std::function<void()> c)
        : object (o), what (address (s, kAudioObjectPropertyScopeWildcard, kAudioObjectPropertyElementWildcard)), changed (std::move (c))
    {
        AudioObjectAddPropertyListener (object, &what, &told, this);
    }
    ~Watch() { AudioObjectRemovePropertyListener (object, &what, &told, this); }

    static OSStatus told (AudioObjectID, UInt32, const AudioObjectPropertyAddress*, void* self)
    {
        if (auto& c = static_cast<Watch*> (self)->changed) c();
        return noErr;
    }
};
} // namespace

std::shared_ptr<void> watchDevices (std::function<void()> changed)
{
    return std::make_shared<Watch> (kAudioObjectSystemObject, kAudioHardwarePropertyDevices, std::move (changed));
}

std::vector<Device> devices()
{
    std::vector<Device> out;
    for (auto id : getArray<AudioObjectID> (kAudioObjectSystemObject, address (kAudioHardwarePropertyDevices)))
    {
        Device d;
        d.id = id;
        d.name = getString (id, address (kAudioObjectPropertyName));
        if (d.name.rfind ("_JucePrivateAggregateDevice_", 0) == 0) continue;   // JUCE's own, made while it plays
        if (d.name.rfind (privatePrefix, 0) == 0) continue;                     // and Kalibre's
        d.uid = getString (id, address (kAudioDevicePropertyDeviceUID));
        d.ins = channels (id, true);
        d.outs = channels (id, false);
        if (d.ins == 0 && d.outs == 0) continue;
        d.inNames = channelNames (id, true);
        d.outNames = channelNames (id, false);
        d.rates = ratesOf (id);
        d.bufferSizes = bufferSizesOf (id);
        Float64 rate = 0;
        UInt32 buffer = 0;
        get (id, address (kAudioDevicePropertyNominalSampleRate), rate);
        get (id, address (kAudioDevicePropertyBufferFrameSize), buffer);
        d.rate = rate;
        d.bufferSize = (int) buffer;
        out.push_back (std::move (d));
    }
    return out;
}

std::uint32_t defaultOutput() { return defaultDevice (false); }
std::uint32_t defaultInput() { return defaultDevice (true); }

std::vector<double> sharedRates (const Device& output, const Device& input)
{
    std::vector<double> out;
    for (double r : output.rates)
        if (std::find (input.rates.begin(), input.rates.end(), r) != input.rates.end()) out.push_back (r);
    return out;
}

std::vector<int> sharedBufferSizes (const Device& output, const Device& input)
{
    const auto a = bufferRangeOf (output.id), b = bufferRangeOf (input.id);
    return sizesIn ((int) std::lround (std::max (a.mMinimum, b.mMinimum)), (int) std::lround (std::min (a.mMaximum, b.mMaximum)));
}

std::vector<int> bufferSizes (const Device& d)
{
    return bufferSizesOf (d.id);
}

int defaultBufferSize (const Device& d)
{
    const auto sizes = bufferSizes (d);
    if (sizes.empty()) return 512;
    return std::clamp (512, sizes.front(), sizes.back());
}

//==============================================================================
struct Stream::Impl
{
    AudioObjectID device = 0;
    AudioDeviceIOProcID proc = nullptr;
    double rate = 0;
    int buffer = 0, ins = 0, outs = 0, capacity = 0;
    std::vector<float> inData, outData;            // one run of `capacity` samples per channel
    std::vector<float*> inPtrs, outPtrs;
    std::vector<const float*> inConst;
    Callback callback;
    std::atomic<bool> playing { false };
    std::atomic<long long> blocks { 0 };
    // What the callback sees of the device's channels (all of them, unless two devices were joined).
    int inFirst = 0, inCount = 0, outFirst = 0, outCount = 0;
    AudioObjectID aggregate = 0;   // a private aggregate made by open (output, input, …), destroyed by close
    std::function<void (Event)> onEvent;
    std::vector<std::unique_ptr<Watch>> watches;
    std::atomic<int> overloads { 0 };

    void tell (Event e) { if (onEvent) onEvent (e); }
    void watch()
    {
        watches.clear();
        watches.push_back (std::make_unique<Watch> (device, kAudioDevicePropertyDeviceIsAlive, [this]
        {
            UInt32 alive = 1;
            if (get (device, address (kAudioDevicePropertyDeviceIsAlive), alive) && alive != 0) return;
            playing = false;
            tell (Event::gone);
        }));
        watches.push_back (std::make_unique<Watch> (device, kAudioDevicePropertyNominalSampleRate, [this]
        {
            Float64 now = 0;
            if (! get (device, address (kAudioDevicePropertyNominalSampleRate), now) || std::abs (now - rate) < 0.5) return;
            rate = now;
            tell (Event::rateChanged);
        }));
        watches.push_back (std::make_unique<Watch> (device, kAudioDeviceProcessorOverload, [this] { overloads.fetch_add (1); }));
    }

    static OSStatus ioProc (AudioObjectID, const AudioTimeStamp*, const AudioBufferList* in, const AudioTimeStamp*,
                            AudioBufferList* out, const AudioTimeStamp*, void* self)
    {
        static_cast<Impl*> (self)->play (in, out);
        return noErr;
    }

    // The device's thread: its streams (interleaved or not) to one buffer per channel and back.
    void play (const AudioBufferList* in, AudioBufferList* out)
    {
        int frames = 0;
        if (out != nullptr && out->mNumberBuffers > 0 && out->mBuffers[0].mNumberChannels > 0)
            frames = (int) (out->mBuffers[0].mDataByteSize / (sizeof (float) * out->mBuffers[0].mNumberChannels));
        else if (in != nullptr && in->mNumberBuffers > 0 && in->mBuffers[0].mNumberChannels > 0)
            frames = (int) (in->mBuffers[0].mDataByteSize / (sizeof (float) * in->mBuffers[0].mNumberChannels));
        // Longer than was made room for (a device that changed its size): played in parts.
        for (int done = 0; done < frames;)
        {
            const int n = std::min (capacity, frames - done);
            int ch = 0;
            if (in != nullptr)
                for (UInt32 b = 0; b < in->mNumberBuffers; ++b)
                {
                    const auto& buf = in->mBuffers[b];
                    const int k = (int) buf.mNumberChannels;
                    const auto* src = static_cast<const float*> (buf.mData);
                    for (int c = 0; c < k; ++c, ++ch)
                    {
                        if (ch >= ins) continue;
                        float* dst = inPtrs[(size_t) ch];
                        if (src == nullptr) { std::fill (dst, dst + n, 0.0f); continue; }
                        for (int i = 0; i < n; ++i) dst[i] = src[(size_t) (done + i) * (size_t) k + (size_t) c];
                    }
                }
            for (; ch < ins; ++ch) std::fill (inPtrs[(size_t) ch], inPtrs[(size_t) ch] + n, 0.0f);
            for (int c = 0; c < outs; ++c) std::fill (outPtrs[(size_t) c], outPtrs[(size_t) c] + n, 0.0f);
            if (callback) callback (inConst.data() + inFirst, inCount, outPtrs.data() + outFirst, outCount, n);
            ch = 0;
            if (out != nullptr)
                for (UInt32 b = 0; b < out->mNumberBuffers; ++b)
                {
                    auto& buf = out->mBuffers[b];
                    const int k = (int) buf.mNumberChannels;
                    auto* dst = static_cast<float*> (buf.mData);
                    for (int c = 0; c < k; ++c, ++ch)
                    {
                        if (dst == nullptr) continue;
                        const float* src = ch < outs ? outPtrs[(size_t) ch] : nullptr;
                        for (int i = 0; i < n; ++i) dst[(size_t) (done + i) * (size_t) k + (size_t) c] = src != nullptr ? src[i] : 0.0f;
                    }
                }
            done += n;
        }
        blocks.fetch_add (1, std::memory_order_relaxed);
    }
};

Stream::Stream() : impl (std::make_unique<Impl>()) {}
Stream::~Stream() { close(); }

std::string Stream::open (std::uint32_t device, double rate, int bufferSize)
{
    close();
    auto& m = *impl;
    UInt32 alive = 0;
    if (device == 0 || ! get (device, address (kAudioDevicePropertyDeviceIsAlive), alive) || alive == 0) return "That audio device isn't there.";
    // The rate, if it isn't already: CoreAudio changes it a moment later, so it's waited for.
    Float64 now = 0;
    get (device, address (kAudioDevicePropertyNominalSampleRate), now);
    if (rate > 0 && std::abs (now - rate) > 0.5)
    {
        const Float64 wanted = rate;
        const auto a = address (kAudioDevicePropertyNominalSampleRate);
        if (AudioObjectSetPropertyData (device, &a, 0, nullptr, sizeof (wanted), &wanted) != noErr) return "The audio device can't run at that sample rate.";
        for (int i = 0; i < 100 && std::abs (now - rate) > 0.5; ++i)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
            get (device, address (kAudioDevicePropertyNominalSampleRate), now);
        }
        if (std::abs (now - rate) > 0.5) return "The audio device didn't change to that sample rate.";
    }
    if (bufferSize > 0)
    {
        const UInt32 frames = (UInt32) bufferSize;
        const auto a = address (kAudioDevicePropertyBufferFrameSize);
        AudioObjectSetPropertyData (device, &a, 0, nullptr, sizeof (frames), &frames);
    }
    UInt32 frames = 0;
    get (device, address (kAudioDevicePropertyBufferFrameSize), frames);
    AudioValueRange range {};
    get (device, address (kAudioDevicePropertyBufferFrameSizeRange), range);
    m.device = device;
    m.rate = now;
    m.buffer = (int) frames;
    m.ins = channels (device, true);
    m.outs = channels (device, false);
    m.capacity = std::max ({ (int) frames, 4096, (int) std::lround (range.mMaximum) });
    m.inData.assign ((size_t) (m.ins * m.capacity), 0.0f);
    m.outData.assign ((size_t) (m.outs * m.capacity), 0.0f);
    m.inPtrs.clear();
    m.outPtrs.clear();
    m.inConst.clear();
    for (int c = 0; c < m.ins; ++c) { m.inPtrs.push_back (m.inData.data() + (size_t) c * (size_t) m.capacity); m.inConst.push_back (m.inPtrs.back()); }
    for (int c = 0; c < m.outs; ++c) m.outPtrs.push_back (m.outData.data() + (size_t) c * (size_t) m.capacity);
    m.inFirst = 0; m.inCount = m.ins;
    m.outFirst = 0; m.outCount = m.outs;
    m.overloads = 0;
    if (AudioDeviceCreateIOProcID (device, &Impl::ioProc, &m, &m.proc) != noErr || m.proc == nullptr)
    {
        m.device = 0;
        return "The audio device couldn't be opened.";
    }
    m.watch();
    return {};
}

bool Stream::start (Callback c)
{
    auto& m = *impl;
    if (m.proc == nullptr) return false;
    if (m.playing) return true;
    m.callback = std::move (c);
    m.blocks = 0;
    m.playing = AudioDeviceStart (m.device, m.proc) == noErr;
    return m.playing;
}

void Stream::stop()
{
    auto& m = *impl;
    if (m.proc != nullptr && m.playing.exchange (false)) AudioDeviceStop (m.device, m.proc);   // returns once its thread has left the callback
}

void Stream::close()
{
    stop();
    auto& m = *impl;
    m.watches.clear();   // told nothing more about it
    if (m.proc != nullptr) AudioDeviceDestroyIOProcID (m.device, m.proc);
    m.proc = nullptr;
    m.device = 0;
    m.callback = nullptr;
    if (m.aggregate != 0)
    {
        const auto status = AudioHardwareDestroyAggregateDevice (m.aggregate);
        if (status != noErr) std::fprintf (stderr, "kf::coreaudio: the joined device wasn't taken away (%d)\n", (int) status);
    }
    m.aggregate = 0;
}

namespace
{
// A device's own sub-devices if it's an aggregate, or itself.
std::vector<AudioObjectID> partsOf (AudioObjectID id)
{
    AudioClassID cls = 0;
    if (get (id, address (kAudioObjectPropertyClass), cls) && cls == kAudioAggregateDeviceClassID)
        if (auto subs = getArray<AudioObjectID> (id, address (kAudioAggregateDevicePropertyActiveSubDeviceList)); ! subs.empty()) return subs;
    return { id };
}

// Private aggregates left by a Kalibre that's no longer running (a crash), taken away.
void clearStaleAggregates()
{
    for (auto id : getArray<AudioObjectID> (kAudioObjectSystemObject, address (kAudioHardwarePropertyDevices)))
    {
        const auto name = getString (id, address (kAudioObjectPropertyName));
        if (name.rfind (privatePrefix, 0) != 0) continue;
        const int pid = std::atoi (name.c_str() + std::char_traits<char>::length (privatePrefix));
        if (pid > 0 && pid != (int) getpid() && ::kill (pid, 0) != 0 && errno == ESRCH) AudioHardwareDestroyAggregateDevice (id);
    }
}

void setString (CFMutableDictionaryRef d, const char* key, const std::string& value)
{
    auto k = CFStringCreateWithCString (nullptr, key, kCFStringEncodingUTF8);
    auto v = CFStringCreateWithCString (nullptr, value.c_str(), kCFStringEncodingUTF8);
    CFDictionarySetValue (d, k, v);
    CFRelease (k);
    CFRelease (v);
}

void setInt (CFMutableDictionaryRef d, const char* key, int value)
{
    auto k = CFStringCreateWithCString (nullptr, key, kCFStringEncodingUTF8);
    auto v = CFNumberCreate (nullptr, kCFNumberIntType, &value);
    CFDictionarySetValue (d, k, v);
    CFRelease (k);
    CFRelease (v);
}
} // namespace

std::string Stream::open (std::uint32_t output, std::uint32_t input, double rate, int bufferSize)
{
    if (output == 0 || input == 0 || output == input) return open (output != 0 ? output : input, rate, bufferSize);
    close();
    clearStaleAggregates();
    // The parts, the output's first (its clock leads, as JUCE's does), each once.
    std::vector<AudioObjectID> parts;
    for (auto id : partsOf (output)) if (std::find (parts.begin(), parts.end(), id) == parts.end()) parts.push_back (id);
    for (auto id : partsOf (input)) if (std::find (parts.begin(), parts.end(), id) == parts.end()) parts.push_back (id);
    auto firstOf = [&] (AudioObjectID device, bool in)
    {
        const auto first = partsOf (device).front();
        int at = 0;
        for (auto id : parts) { if (id == first) break; at += channels (id, in); }
        return at;
    };
    const auto clock = getString (partsOf (output).front(), address (kAudioDevicePropertyDeviceUID));
    auto subs = CFArrayCreateMutable (nullptr, 0, &kCFTypeArrayCallBacks);
    for (auto id : parts)
    {
        auto sub = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        const auto uid = getString (id, address (kAudioDevicePropertyDeviceUID));
        setString (sub, kAudioSubDeviceUIDKey, uid);
        setInt (sub, kAudioSubDeviceDriftCompensationKey, uid != clock ? 1 : 0);
        setInt (sub, kAudioSubDeviceDriftCompensationQualityKey, (int) kAudioSubDeviceDriftCompensationHighQuality);
        CFArrayAppendValue (subs, sub);
        CFRelease (sub);
    }
    auto description = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const auto name = std::string (privatePrefix) + std::to_string ((int) getpid());
    auto uuid = CFUUIDCreate (nullptr);
    auto uuidString = CFUUIDCreateString (nullptr, uuid);
    setString (description, kAudioAggregateDeviceNameKey, name);
    setString (description, kAudioAggregateDeviceUIDKey, toString (uuidString));
    CFRelease (uuidString);
    CFRelease (uuid);
    setString (description, kAudioAggregateDeviceClockDeviceKey, clock);
   #if defined(kAudioAggregateDeviceMainSubDeviceKey)
    setString (description, kAudioAggregateDeviceMainSubDeviceKey, clock);
   #else
    setString (description, kAudioAggregateDeviceMasterSubDeviceKey, clock);
   #endif
    setInt (description, kAudioAggregateDeviceIsPrivateKey, 1);
    auto key = CFStringCreateWithCString (nullptr, kAudioAggregateDeviceSubDeviceListKey, kCFStringEncodingUTF8);
    CFDictionarySetValue (description, key, subs);
    CFRelease (key);
    CFRelease (subs);
    AudioObjectID made = 0;
    const auto status = AudioHardwareCreateAggregateDevice (description, &made);
    CFRelease (description);
    if (status != noErr || made == 0) return "The two audio devices couldn't be joined.";
    // It takes a moment to be ready with all its channels.
    const int wantIns = firstOf (input, true) + channels (input, true), wantOuts = channels (output, false);
    for (int i = 0; i < 100 && (channels (made, true) < wantIns || channels (made, false) < wantOuts); ++i)
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
    const auto error = open (made, rate, bufferSize);
    if (! error.empty()) { AudioHardwareDestroyAggregateDevice (made); return error; }
    auto& m = *impl;
    m.aggregate = made;
    m.outFirst = firstOf (output, false);
    m.outCount = std::min (channels (output, false), std::max (0, m.outs - m.outFirst));
    m.inFirst = firstOf (input, true);
    m.inCount = std::min (channels (input, true), std::max (0, m.ins - m.inFirst));
    return {};
}

bool Stream::isOpen() const { return impl->proc != nullptr; }
bool Stream::isPlaying() const { return impl->playing; }
double Stream::rate() const { return impl->rate; }
int Stream::bufferSize() const { return impl->buffer; }
int Stream::numIns() const { return impl->inCount; }
int Stream::numOuts() const { return impl->outCount; }
int Stream::outputLatency() const { return impl->device != 0 && impl->outs > 0 ? latencyOf (impl->device, false) : 0; }
int Stream::inputLatency() const { return impl->device != 0 && impl->ins > 0 ? latencyOf (impl->device, true) : 0; }
long long Stream::blocks() const { return impl->blocks; }
int Stream::overloads() const { return impl->overloads; }
void Stream::onEvent (std::function<void (Event)> f) { impl->onEvent = std::move (f); }
void Stream::simulate (Event e) { impl->tell (e); }

void* Stream::copyWorkgroup() const
{
    if (impl->device == 0) return nullptr;
   #if defined(MAC_OS_VERSION_11_0)
    if (__builtin_available (macOS 11.0, *))
    {
        void* wg = nullptr;   // an os_workgroup_t, retained for us
        UInt32 size = sizeof (wg);
        const auto a = address (kAudioDevicePropertyIOThreadOSWorkgroup);
        if (AudioObjectGetPropertyData (impl->device, &a, 0, nullptr, &size, &wg) == noErr) return wg;
    }
   #endif
    return nullptr;
}

} // namespace kf::coreaudio

#endif
