// kf::alsa: see Alsa.h and docs/framework/alsa.md.
#include "Alsa.h"

#if defined(__linux__) && defined(KF_HAS_ALSA)

#include <alsa/asoundlib.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

namespace kf::alsa
{

namespace
{
// JUCE's list of common rates, tried on each device.
// (SampleRateHelpers::getCommonSampleRates: 8000, 11025 and 12000, each doubled up to 768000.)
constexpr double commonRates[] { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 64000, 88200,
                                 96000, 128000, 176400, 192000, 256000, 352800, 384000, 512000, 705600, 768000 };

void silent (const char*, int, const char*, int, const char*, ...) {}

struct Quiet
{
    Quiet() { snd_lib_error_set_handler (&silent); }
};

void quiet() { static Quiet q; }

// PipeWire 1.6.0 to 1.6.2 crash past 64 channels (JUCE's check, the same).
bool pipeWireChannelCrash()
{
    if (void* lib = dlopen ("libpipewire-0.3.so.0", RTLD_NOW | RTLD_NOLOAD))
    {
        using Check = bool (*) (int, int, int);
        bool crash = false;
        if (auto* check = reinterpret_cast<Check> (dlsym (lib, "pw_check_library_version")))
            crash = check (1, 6, 0) && ! check (1, 6, 3);
        dlclose (lib);
        return crash;
    }
    return false;
}

void channelsOf (snd_pcm_t* h, unsigned& minChans, unsigned& maxChans)
{
    snd_pcm_hw_params_t* p;
    snd_pcm_hw_params_alloca (&p);
    if (snd_pcm_hw_params_any (h, p) < 0) return;
    snd_pcm_hw_params_get_channels_min (p, &minChans);
    snd_pcm_hw_params_get_channels_max (p, &maxChans);
    // Plug-in devices offer counts nothing backs (plughw says 10000): clamped as JUCE does.
    const unsigned limit = snd_pcm_type (h) == SND_PCM_TYPE_IOPLUG && pipeWireChannelCrash() ? 64u : 256u;
    maxChans = std::min (maxChans, limit);
    minChans = std::min (minChans, maxChans);
}

void ratesOf (snd_pcm_t* h, std::vector<double>& rates)
{
    snd_pcm_hw_params_t* p;
    snd_pcm_hw_params_alloca (&p);
    for (double r : commonRates)
        if (snd_pcm_hw_params_any (h, p) >= 0 && snd_pcm_hw_params_test_rate (h, p, (unsigned) r, 0) == 0
            && std::find (rates.begin(), rates.end(), r) == rates.end())
            rates.push_back (r);
}

void probe (const std::string& id, bool forInput, unsigned& minChans, unsigned& maxChans, std::vector<double>& rates)
{
    minChans = maxChans = 0;
    if (id.empty()) return;
    snd_pcm_t* h = nullptr;
    if (snd_pcm_open (&h, id.c_str(), forInput ? SND_PCM_STREAM_CAPTURE : SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) < 0) return;
    channelsOf (h, minChans, maxChans);
    ratesOf (h, rates);
    snd_pcm_close (h);
}

std::string hint (const void* h, const char* type)
{
    char* s = snd_device_name_get_hint (h, type);
    std::string out = s != nullptr ? s : "";
    std::free (s);
    return out;
}

bool startsWith (const std::string& s, const char* start) { return s.rfind (start, 0) == 0; }

template <typename T>
void moveToFront (std::vector<T>& ids, std::vector<T>& names, const std::string& id)
{
    auto it = std::find (ids.begin(), ids.end(), id);
    if (it == ids.end()) return;
    const auto k = (size_t) (it - ids.begin());
    std::rotate (ids.begin(), ids.begin() + (long) k, ids.begin() + (long) k + 1);
    std::rotate (names.begin(), names.begin() + (long) k, names.begin() + (long) k + 1);
}
} // namespace

Listing list()
{
    quiet();
    Listing l;
    void** hints = nullptr;
    if (snd_device_name_hint (-1, "pcm", &hints) == 0)
    {
        for (char** h = (char**) hints; *h != nullptr; ++h)
        {
            const auto id = hint (*h, "NAME"), description = hint (*h, "DESC"), ioid = hint (*h, "IOID");
            if (id.empty() || startsWith (id, "default:") || startsWith (id, "sysdefault:") || startsWith (id, "plughw:") || id == "null")
                continue;
            std::string name = description;
            std::replace (name.begin(), name.end(), '\n', '\x01');
            for (size_t k; (k = name.find ('\x01')) != std::string::npos;) name.replace (k, 1, "; ");
            if (name.empty()) name = id;
            // dmix only plays and dsnoop only records, whatever ALSA says.
            const bool isOutput = ioid != "Input" && ! startsWith (id, "dsnoop");
            const bool isInput = ioid != "Output" && ! startsWith (id, "dmix");
            if (isInput) { l.inIds.push_back (id); l.inNames.push_back (name); }
            if (isOutput) { l.outIds.push_back (id); l.outNames.push_back (name); }
        }
        snd_device_name_free_hint (hints);
    }
    // "default" and "pulse" shown even when ALSA doesn't list them, if they open.
    auto test = [&] (const char* id, const char* outName, const char* inName)
    {
        unsigned a = 0, outs = 0, b = 0, ins = 0;
        std::vector<double> rates;
        probe (id, false, a, outs, rates);
        probe (id, true, b, ins, rates);
        if ((outs == 0 && ins == 0) || rates.empty()) return;
        if (ins > 0) { l.inIds.push_back (id); l.inNames.push_back (inName); }
        if (outs > 0) { l.outIds.push_back (id); l.outNames.push_back (outName); }
    };
    if (std::find (l.outIds.begin(), l.outIds.end(), "default") == l.outIds.end()) test ("default", "Default ALSA Output", "Default ALSA Input");
    if (std::find (l.outIds.begin(), l.outIds.end(), "pulse") == l.outIds.end()) test ("pulse", "Pulseaudio output", "Pulseaudio input");
    // "default" first, then "pulse".
    moveToFront (l.outIds, l.outNames, "pulse");
    moveToFront (l.inIds, l.inNames, "pulse");
    moveToFront (l.outIds, l.outNames, "default");
    moveToFront (l.inIds, l.inNames, "default");
    return l;
}

Properties properties (const std::string& inputId, const std::string& outputId)
{
    quiet();
    Properties p;
    std::vector<double> inRates, outRates;
    probe (inputId, true, p.minIns, p.maxIns, inRates);
    probe (outputId, false, p.minOuts, p.maxOuts, outRates);
    // Both: only the rates both take, so they can't run at different ones.
    if (inRates.empty()) p.rates = outRates;
    else if (outRates.empty()) p.rates = inRates;
    else for (double r : inRates) if (std::find (outRates.begin(), outRates.end(), r) != outRates.end()) p.rates.push_back (r);
    std::sort (p.rates.begin(), p.rates.end());
    return p;
}

std::vector<int> bufferSizes()
{
    std::vector<int> r;
    for (int i = 0, n = 16; i < 50; ++i)
    {
        r.push_back (n);
        n += n < 64 ? 16 : n < 512 ? 32 : n < 1024 ? 64 : n < 2048 ? 128 : 256;
    }
    return r;
}

void reloadConfig() { snd_config_update_free_global(); }

//==============================================================================
namespace
{
enum class Format { float32, int32, int24in3, int24in32, int16 };

// One direction of a stream: the PCM, its format, and room to convert.
struct Pcm
{
    snd_pcm_t* handle = nullptr;
    std::string error;
    bool input = false, interleaved = true;
    Format format = Format::float32;
    int bits = 16, channels = 0, latency = 0;
    int xruns = 0;
    std::vector<unsigned char> scratch;          // interleaved samples
    std::vector<std::vector<unsigned char>> each; // or one per channel
    std::vector<void*> eachPtrs;

    ~Pcm() { closeNow(); }
    void closeNow() { if (handle != nullptr) snd_pcm_close (handle); handle = nullptr; }

    int bytes() const { return format == Format::int16 ? 2 : format == Format::int24in3 ? 3 : 4; }

    bool fail (int e) { if (e >= 0) return false; error = snd_strerror (e); return true; }

    bool open (const std::string& id, bool forInput)
    {
        input = forInput;
        const int e = snd_pcm_open (&handle, id.c_str(), forInput ? SND_PCM_STREAM_CAPTURE : SND_PCM_STREAM_PLAYBACK, SND_PCM_ASYNC);
        if (e >= 0) return true;
        handle = nullptr;
        if (-e == EBUSY) error = "The device \"" + id + "\" is busy (another application is using it).";
        else if (-e == ENOENT) error = "The device \"" + id + "\" is not available.";
        else error = std::string ("Could not open ") + (forInput ? "input" : "output") + " device \"" + id + "\": " + snd_strerror (e) + " (" + std::to_string (e) + ")";
        return false;
    }

    // JUCE's settings, the same order of formats and the same periods, so the same latency.
    bool set (unsigned rate, int numChannels, int bufferSize)
    {
        snd_pcm_hw_params_t* hw;
        snd_pcm_hw_params_alloca (&hw);
        if (snd_pcm_hw_params_any (handle, hw) < 0) { error = "Broken configuration for this PCM: no configurations available"; return false; }
        if (snd_pcm_hw_params_set_access (handle, hw, SND_PCM_ACCESS_RW_INTERLEAVED) >= 0) interleaved = true;
        else if (snd_pcm_hw_params_set_access (handle, hw, SND_PCM_ACCESS_RW_NONINTERLEAVED) >= 0) interleaved = false;
        else { error = "device doesn't support interleaved or non-interleaved access"; return false; }
        const std::pair<snd_pcm_format_t, Format> formats[] {
            { SND_PCM_FORMAT_FLOAT_LE, Format::float32 }, { SND_PCM_FORMAT_S32_LE, Format::int32 },
            { SND_PCM_FORMAT_S24_3LE, Format::int24in3 }, { SND_PCM_FORMAT_S24_LE, Format::int24in32 },
            { SND_PCM_FORMAT_S16_LE, Format::int16 } };
        bits = 0;
        for (auto& [f, ours] : formats)
            if (snd_pcm_hw_params_set_format (handle, hw, f) >= 0)
            {
                format = ours;
                bits = ours == Format::int16 ? 16 : ours == Format::int24in3 ? 24 : 32;
                break;
            }
        if (bits == 0) { error = "device doesn't support a compatible PCM format"; return false; }
        int dir = 0;
        unsigned periods = 4;
        snd_pcm_uframes_t perPeriod = (snd_pcm_uframes_t) bufferSize;
        if (fail (snd_pcm_hw_params_set_rate_near (handle, hw, &rate, nullptr))
            || fail (snd_pcm_hw_params_set_channels (handle, hw, (unsigned) numChannels))
            || fail (snd_pcm_hw_params_set_periods_near (handle, hw, &periods, &dir))
            || fail (snd_pcm_hw_params_set_period_size_near (handle, hw, &perPeriod, &dir))
            || fail (snd_pcm_hw_params (handle, hw)))
            return false;
        snd_pcm_uframes_t frames = 0;
        if (fail (snd_pcm_hw_params_get_period_size (hw, &frames, &dir)) || fail (snd_pcm_hw_params_get_periods (hw, &periods, &dir)))
            latency = 0;
        else
            latency = (int) frames * ((int) periods - 1);   // as JACK guesses it, and JUCE
        snd_pcm_sw_params_t* sw;
        snd_pcm_sw_params_alloca (&sw);
        snd_pcm_uframes_t boundary = 0;
        if (fail (snd_pcm_sw_params_current (handle, sw)) || fail (snd_pcm_sw_params_get_boundary (sw, &boundary))
            || fail (snd_pcm_sw_params_set_silence_threshold (handle, sw, 0))
            || fail (snd_pcm_sw_params_set_silence_size (handle, sw, boundary))
            || fail (snd_pcm_sw_params_set_start_threshold (handle, sw, perPeriod))
            || fail (snd_pcm_sw_params_set_stop_threshold (handle, sw, boundary))
            || fail (snd_pcm_sw_params (handle, sw)))
            return false;
        channels = numChannels;
        // Room for the largest block the thread will move, made now, not on the thread.
        const size_t most = (size_t) std::max (bufferSize, latency) + 16;
        scratch.assign (most * (size_t) channels * (size_t) bytes(), 0);
        each.assign ((size_t) channels, std::vector<unsigned char> (most * (size_t) bytes(), 0));
        eachPtrs.resize ((size_t) channels);
        for (int c = 0; c < channels; ++c) eachPtrs[(size_t) c] = each[(size_t) c].data();
        return true;
    }

    static float clamp1 (float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; }

    void toDevice (const float* src, unsigned char* dst, int n, int stride) const
    {
        for (int i = 0; i < n; ++i, dst += stride)
        {
            const float v = src[i];
            switch (format)
            {
                case Format::float32: std::memcpy (dst, &v, 4); break;
                case Format::int32:     { const auto s = (std::int32_t) std::lrint ((double) clamp1 (v) * 2147483647.0); std::memcpy (dst, &s, 4); break; }
                case Format::int24in32: { const auto s = (std::int32_t) std::max (-8388608L, std::min (8388607L, std::lrint (v * 8388608.0f))); std::memcpy (dst, &s, 4); break; }
                case Format::int24in3:  { const auto s = (std::int32_t) std::max (-8388608L, std::min (8388607L, std::lrint (v * 8388608.0f)));
                                          dst[0] = (unsigned char) s; dst[1] = (unsigned char) (s >> 8); dst[2] = (unsigned char) (s >> 16); break; }
                case Format::int16:     { const auto s = (std::int16_t) std::max (-32768L, std::min (32767L, std::lrint (v * 32768.0f))); std::memcpy (dst, &s, 2); break; }
            }
        }
    }

    void fromDevice (const unsigned char* src, float* dst, int n, int stride) const
    {
        for (int i = 0; i < n; ++i, src += stride)
        {
            switch (format)
            {
                case Format::float32: std::memcpy (&dst[i], src, 4); break;
                case Format::int32:     { std::int32_t s; std::memcpy (&s, src, 4); dst[i] = (float) (s / 2147483648.0); break; }
                case Format::int24in32: { std::int32_t s; std::memcpy (&s, src, 4); s = (s << 8) >> 8; dst[i] = (float) s / 8388608.0f; break; }
                case Format::int24in3:  { std::int32_t s = (std::int32_t) ((std::uint32_t) src[0] << 8 | (std::uint32_t) src[1] << 16 | (std::uint32_t) src[2] << 24) >> 8;
                                          dst[i] = (float) s / 8388608.0f; break; }
                case Format::int16:     { std::int16_t s; std::memcpy (&s, src, 2); dst[i] = (float) s / 32768.0f; break; }
            }
        }
    }

    bool write (float* const* data, int n)
    {
        snd_pcm_sframes_t done;
        const int b = bytes();
        if (interleaved)
        {
            for (int c = 0; c < channels; ++c) toDevice (data[c], scratch.data() + c * b, n, b * channels);
            done = snd_pcm_writei (handle, scratch.data(), (snd_pcm_uframes_t) n);
        }
        else
        {
            for (int c = 0; c < channels; ++c) toDevice (data[c], each[(size_t) c].data(), n, b);
            done = snd_pcm_writen (handle, eachPtrs.data(), (snd_pcm_uframes_t) n);
        }
        if (done < 0)
        {
            if (done == -EPIPE) ++xruns;
            if (fail (snd_pcm_recover (handle, (int) done, 1))) return false;
        }
        return true;
    }

    bool read (float* const* data, int n)
    {
        snd_pcm_sframes_t got;
        const int b = bytes();
        if (interleaved)
        {
            std::memset (scratch.data(), 0, (size_t) n * (size_t) channels * (size_t) b);
            got = snd_pcm_readi (handle, scratch.data(), (snd_pcm_uframes_t) n);
        }
        else
            got = snd_pcm_readn (handle, eachPtrs.data(), (snd_pcm_uframes_t) n);
        if (got < 0)
        {
            if (got == -EPIPE) ++xruns;
            if (fail (snd_pcm_recover (handle, (int) got, 1))) return false;
        }
        for (int c = 0; c < channels; ++c)
            if (interleaved) fromDevice (scratch.data() + c * b, data[c], n, b * channels);
            else fromDevice (each[(size_t) c].data(), data[c], n, b);
        return true;
    }
};
} // namespace

struct Stream::Impl
{
    std::unique_ptr<Pcm> in, out;
    std::vector<std::vector<float>> inBuffers, outBuffers;
    std::vector<float*> inAll, outAll;
    std::vector<const float*> insNow;
    std::vector<float*> outsNow;
    std::vector<int> activeIns, activeOuts;
    double rate = 0;
    int bufferSize = 0;
    std::thread thread;
    std::atomic<bool> running { false }, inIo { false }, opened { false };
    std::atomic<long> blocks { 0 };
    std::mutex callbackLock;   // taken by start/stop only while the thread is between blocks
    Callback callback;
    std::atomic<bool> hasCallback { false };
    std::string error;

    void run()
    {
        // As real-time as the system lets this process be; JUCE's asks for "high".
        sched_param sp {};
        sp.sched_priority = std::max (1, sched_get_priority_max (SCHED_FIFO) - 10);
        pthread_setschedparam (pthread_self(), SCHED_FIFO, &sp);

        while (running.load())
        {
            if (in != nullptr && in->handle != nullptr)
            {
                if (out == nullptr || out->handle == nullptr)
                {
                    snd_pcm_wait (in->handle, 2000);
                    if (! running.load()) break;
                    const auto avail = snd_pcm_avail_update (in->handle);
                    if (avail < 0) snd_pcm_recover (in->handle, (int) avail, 0);
                }
                inIo = true;
                if (! in->read (inAll.data(), bufferSize)) break;
                inIo = false;
            }
            if (! running.load()) break;
            {
                std::unique_lock<std::mutex> l (callbackLock, std::try_to_lock);
                if (l.owns_lock() && hasCallback.load())
                {
                    for (size_t k = 0; k < activeIns.size(); ++k) insNow[k] = inAll[(size_t) activeIns[k]];
                    for (size_t k = 0; k < activeOuts.size(); ++k) outsNow[k] = outAll[(size_t) activeOuts[k]];
                    callback (insNow.data(), (int) insNow.size(), outsNow.data(), (int) outsNow.size(), bufferSize);
                }
                else
                    for (auto* o : outAll) std::fill (o, o + bufferSize, 0.0f);
            }
            blocks.fetch_add (1);
            if (out != nullptr && out->handle != nullptr)
            {
                snd_pcm_wait (out->handle, 2000);
                if (! running.load()) break;
                const auto avail = snd_pcm_avail_update (out->handle);
                if (avail < 0) snd_pcm_recover (out->handle, (int) avail, 0);
                inIo = true;
                if (! out->write (outAll.data(), bufferSize)) break;
                inIo = false;
            }
        }
        inIo = false;
    }
};

Stream::Stream() : impl (std::make_unique<Impl>()) {}
Stream::~Stream() { close(); }

std::string Stream::open (const std::string& inputId, const std::string& outputId, int numIns, int numOuts,
                          std::vector<int> activeIns, std::vector<int> activeOuts, double rate, int bufferSize)
{
    close();
    quiet();
    auto& m = *impl;
    m.error.clear();
    m.rate = rate;
    m.bufferSize = bufferSize;
    m.activeIns = std::move (activeIns);
    m.activeOuts = std::move (activeOuts);
    m.inBuffers.assign ((size_t) std::max (0, numIns), std::vector<float> ((size_t) bufferSize, 0.0f));
    m.outBuffers.assign ((size_t) std::max (0, numOuts), std::vector<float> ((size_t) std::max (bufferSize, 1), 0.0f));
    m.inAll.clear(); m.outAll.clear();
    for (auto& b : m.inBuffers) m.inAll.push_back (b.data());
    for (auto& b : m.outBuffers) m.outAll.push_back (b.data());
    m.insNow.assign (m.activeIns.size(), nullptr);
    m.outsNow.assign (m.activeOuts.size(), nullptr);

    // The input opened first: JUCE heard of drivers that fail the other way round.
    if (! m.activeIns.empty() && ! inputId.empty())
    {
        m.in = std::make_unique<Pcm>();
        if (! m.in->open (inputId, true) || ! m.in->set ((unsigned) rate, numIns, bufferSize)) { m.error = m.in->error; m.in.reset(); return m.error; }
    }
    if (! m.activeOuts.empty() && ! outputId.empty())
    {
        m.out = std::make_unique<Pcm>();
        if (! m.out->open (outputId, false) || ! m.out->set ((unsigned) rate, numOuts, bufferSize)) { m.error = m.out->error; m.out.reset(); m.in.reset(); return m.error; }
    }
    if (m.in == nullptr && m.out == nullptr) return m.error = "no channels";
    if (m.in != nullptr && m.out != nullptr) snd_pcm_link (m.out->handle, m.in->handle);
    if (m.in != nullptr && m.in->fail (snd_pcm_prepare (m.in->handle))) return m.error = m.in->error;
    if (m.out != nullptr && m.out->fail (snd_pcm_prepare (m.out->handle))) return m.error = m.out->error;
    // Linked, the first read starts the output too and takes as much from it: silence first.
    if (m.in != nullptr && m.out != nullptr && m.out->latency > 0)
    {
        std::vector<std::vector<float>> silence ((size_t) numOuts, std::vector<float> ((size_t) m.out->latency, 0.0f));
        std::vector<float*> ptrs;
        for (auto& s : silence) ptrs.push_back (s.data());
        m.out->write (ptrs.data(), m.out->latency);
    }
    m.blocks = 0;
    m.running = true;
    m.thread = std::thread ([this] { impl->run(); });
    for (int k = 0; k < 1000 && m.blocks.load() == 0; ++k)
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    if (m.blocks.load() == 0) { close(); return impl->error = "device didn't start"; }
    m.opened = true;
    return {};
}

void Stream::start (Callback cb)
{
    std::lock_guard<std::mutex> l (impl->callbackLock);
    impl->callback = std::move (cb);
    impl->hasCallback = (bool) impl->callback;
}

void Stream::stop()
{
    std::lock_guard<std::mutex> l (impl->callbackLock);   // waits for a block in the callback to finish
    impl->hasCallback = false;
    impl->callback = nullptr;
}

void Stream::close()
{
    auto& m = *impl;
    stop();
    if (m.thread.joinable())
    {
        m.running = false;
        // Stuck writing to a suspended server: closing the device lets it go, as JUCE does.
        const long before = m.blocks.load();
        const int periodMs = m.rate > 0 ? (int) (1000.0 * m.bufferSize / m.rate) : 0;
        for (int waited = 0; waited < 400 + std::min (2000, periodMs) && m.inIo.load() && m.blocks.load() == before; waited += 5)
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        if (m.inIo.load() && m.blocks.load() == before)
        {
            if (m.out != nullptr) m.out->closeNow();
            if (m.in != nullptr) m.in->closeNow();
        }
        m.thread.join();
    }
    m.in.reset();
    m.out.reset();
    m.opened = false;
}

bool Stream::isOpen() const { return impl->opened.load(); }
bool Stream::isPlaying() const { return impl->opened.load() && impl->hasCallback.load(); }
double Stream::rate() const { return impl->rate; }
int Stream::bufferSize() const { return impl->bufferSize; }
int Stream::bitDepth() const { return impl->out != nullptr ? impl->out->bits : impl->in != nullptr ? impl->in->bits : 16; }
int Stream::inputLatency() const { return impl->in != nullptr ? impl->in->latency : 0; }
int Stream::outputLatency() const { return impl->out != nullptr ? impl->out->latency : 0; }
int Stream::xruns() const { return (impl->out != nullptr ? impl->out->xruns : 0) + (impl->in != nullptr ? impl->in->xruns : 0); }
long Stream::blocks() const { return impl->blocks.load(); }

} // namespace kf::alsa

#endif
