// kf::wasapi: see Wasapi.h and docs/framework/wasapi.md. Built as JUCE's WASAPI is
// (juce_WASAPI_windows.cpp), step for step where it decides what's listed and how a
// device opens, so the two agree; Kalibre's own words where it only moves sound.
#include "Wasapi.h"

#if defined(_WIN32)

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <avrt.h>
#include <mmreg.h>
#include <ksmedia.h>
#include <propsys.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>

using Microsoft::WRL::ComPtr;

namespace kf::wasapi
{

namespace
{
// JUCE's common rates, each tried.
// (SampleRateHelpers::getCommonSampleRates: 8000, 11025 and 12000, each doubled up to 768000.)
constexpr double commonRates[] { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 64000, 88200,
                                 96000, 128000, 176400, 192000, 256000, 352800, 384000, 512000, 705600, 768000 };
constexpr int maxChannelsToQuery = 64;   // JUCE's AudioChannelSet::maxChannelsOfNamedLayout
constexpr DWORD eventCallback = 0x40000, autoConvertPcm = 0x80000000, srcDefaultQuality = 0x8000000;
const HRESULT bufferSizeNotAligned = MAKE_HRESULT (1, 0x889, 0x19);
const HRESULT bufferEmpty = MAKE_HRESULT (0, 0x889, 0x1);

// COM on this thread for as long as it's needed (already there on JUCE's message thread).
struct Com
{
    HRESULT hr;
    explicit Com (DWORD model = COINIT_APARTMENTTHREADED) : hr (CoInitializeEx (nullptr, model)) {}
    ~Com() { if (SUCCEEDED (hr)) CoUninitialize(); }
};

std::string utf8 (const wchar_t* w)
{
    if (w == nullptr) return {};
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s ((size_t) n - 1, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

bool isExclusive (Mode m) { return m == Mode::exclusive; }
bool isLowLatency (Mode m) { return m == Mode::lowLatency; }
bool convertsRate (Mode m) { return m == Mode::shared; }

int refTimeToSamples (REFERENCE_TIME t, double rate) { return (int) std::lround (rate * (double) t * 0.0000001); }
REFERENCE_TIME samplesToRefTime (int n, double rate) { return (REFERENCE_TIME) ((n * 10000.0 * 1000.0 / rate) + 0.5); }

void copyFormat (WAVEFORMATEXTENSIBLE& dest, const WAVEFORMATEX* src)
{
    std::memcpy (&dest, src, src->wFormatTag == WAVE_FORMAT_EXTENSIBLE ? sizeof (WAVEFORMATEXTENSIBLE) : sizeof (WAVEFORMATEX));
}

std::string idOf (IMMDevice* d)
{
    LPWSTR id = nullptr;
    std::string s;
    if (SUCCEEDED (d->GetId (&id))) { s = utf8 (id); CoTaskMemFree (id); }
    return s;
}

EDataFlow flowOf (IMMDevice* d)
{
    EDataFlow flow = eRender;
    ComPtr<IMMEndpoint> e;
    if (SUCCEEDED (d->QueryInterface (__uuidof (IMMEndpoint), (void**) e.GetAddressOf()))) e->GetDataFlow (&flow);
    return flow;
}

ComPtr<IMMDeviceEnumerator> enumerator()
{
    ComPtr<IMMDeviceEnumerator> e;
    CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) e.GetAddressOf());
    return e;
}

// A bounded first-in first-out of frames, as JUCE's SingleThreadedAbstractFifo: a power
// of two, written and read in at most two pieces.
struct Fifo
{
    int size = 0, start = 0, count = 0;
    void reset (int n) { size = n; start = 0; count = 0; }
    int free() const { return size - count; }
    template <typename Fn> void write (int n, Fn&& fn)   // fn (fifoIndex, length, offsetInSource)
    {
        int at = (start + count) & (size - 1), done = 0;
        while (done < n) { const int len = std::min (n - done, size - at); fn (at, len, done); done += len; at = (at + len) & (size - 1); }
        count += n;
    }
    template <typename Fn> void read (int n, Fn&& fn)
    {
        int done = 0;
        while (done < n) { const int len = std::min (n - done, size - start); fn (start, len, done); done += len; start = (start + len) & (size - 1); }
        count -= n;
    }
};

int nextPowerOfTwo (int n) { int p = 1; while (p < n) p <<= 1; return p; }

struct Format { bool isFloat; int bits; int bytes; };
constexpr Format formatsToTry[] { { true, 32, 4 }, { false, 32, 4 }, { false, 24, 4 }, { false, 24, 3 },
                                  { false, 20, 4 }, { false, 20, 3 }, { false, 16, 2 } };

DWORD lowestBits (int n) { return n < 32 ? (DWORD) ((1u << n) - 1u) : 0; }

std::optional<WAVEFORMATEXTENSIBLE> tryFormat (const Format& f, IAudioClient* c, Mode mode, int channels, double rate, DWORD mask)
{
    WAVEFORMATEXTENSIBLE format {};
    if (channels <= 2 && f.bits <= 16) format.Format.wFormatTag = WAVE_FORMAT_PCM;
    else
    {
        format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        format.Format.cbSize = sizeof (WAVEFORMATEXTENSIBLE) - sizeof (WAVEFORMATEX);
    }
    format.Format.nSamplesPerSec = (DWORD) rate;
    format.Format.nChannels = (WORD) channels;
    format.Format.wBitsPerSample = (WORD) (8 * f.bytes);
    format.Samples.wValidBitsPerSample = (WORD) f.bits;
    format.Format.nBlockAlign = (WORD) (format.Format.nChannels * format.Format.wBitsPerSample / 8);
    format.Format.nAvgBytesPerSec = format.Format.nSamplesPerSec * format.Format.nBlockAlign;
    format.SubFormat = f.isFloat ? KSDATAFORMAT_SUBTYPE_IEEE_FLOAT : KSDATAFORMAT_SUBTYPE_PCM;
    format.dwChannelMask = mask;
    WAVEFORMATEX* nearest = nullptr;
    HRESULT hr = c->IsFormatSupported (isExclusive (mode) ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED,
                                       (WAVEFORMATEX*) &format, isExclusive (mode) ? nullptr : &nearest);
    if (hr == S_FALSE && nearest != nullptr && (format.Format.nSamplesPerSec == nearest->nSamplesPerSec || convertsRate (mode)))
    {
        copyFormat (format, nearest);
        if (convertsRate (mode))
        {
            format.Format.nSamplesPerSec = (DWORD) rate;
            format.Format.nAvgBytesPerSec = format.Format.nSamplesPerSec * format.Format.nBlockAlign;
        }
        hr = S_OK;
    }
    CoTaskMemFree (nearest);
    if (hr != S_OK) return {};
    return format;
}

//==============================================================================
// Windows telling a client's session changed.
struct SessionEvents final : public IAudioSessionEvents
{
    std::function<void (int)> told;   // 0 inactive, 1 active, 2 expired, 3 rate changed
    LONG refs = 1;
    explicit SessionEvents (std::function<void (int)> f) : told (std::move (f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID iid, void** out) override
    {
        if (iid == __uuidof (IUnknown) || iid == __uuidof (IAudioSessionEvents)) { *out = this; AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override { const auto r = InterlockedDecrement (&refs); if (r == 0) delete this; return (ULONG) r; }
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged (LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnIconPathChanged (LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged (float, BOOL, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged (DWORD, float*, DWORD, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged (LPCGUID, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnStateChanged (AudioSessionState s) override
    {
        if (s == AudioSessionStateInactive) told (0);
        else if (s == AudioSessionStateActive) told (1);
        else if (s == AudioSessionStateExpired) told (2);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected (AudioSessionDisconnectReason r) override
    {
        if (r == DisconnectReasonFormatChanged) told (3);
        return S_OK;
    }
};

// Windows telling the device list changed.
struct DeviceEvents final : public IMMNotificationClient
{
    std::function<void()> changed;
    LONG refs = 1;
    explicit DeviceEvents (std::function<void()> f) : changed (std::move (f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID iid, void** out) override
    {
        if (iid == __uuidof (IUnknown) || iid == __uuidof (IMMNotificationClient)) { *out = this; AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override { const auto r = InterlockedDecrement (&refs); if (r == 0) delete this; return (ULONG) r; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged (LPCWSTR, DWORD) override { changed(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded (LPCWSTR) override { changed(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved (LPCWSTR) override { changed(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged (EDataFlow, ERole, LPCWSTR) override { changed(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged (LPCWSTR, const PROPERTYKEY) override { changed(); return S_OK; }
};

//==============================================================================
// One device, one direction: what it can do, and while open its client.
struct Endpoint
{
    ComPtr<IMMDevice> device;
    Mode mode;
    bool input;
    std::function<void (int)> told;   // session events, as SessionEvents numbers them
    HANDLE event = nullptr;
    ComPtr<IAudioClient> client;
    double sampleRate = 0, defaultSampleRate = 0;
    int numChannels = 0, actualNumChannels = 0, maxNumChannels = 0, defaultNumChannels = 0;
    int minBufferSize = 0, defaultBufferSize = 0, latencySamples = 0;
    int lowLatencyMultiple = 0, lowLatencyMax = 0;
    DWORD defaultMask = 0;
    std::vector<double> rates;
    std::vector<int> channelMaps;     // the chosen channels, in order
    UINT32 actualBufferSize = 0;
    int bytesPerSample = 0, bytesPerFrame = 0;
    bool isFloat = false;
    ComPtr<IAudioSessionControl> session;
    SessionEvents* sessionEvents = nullptr;
    // An input's: its reservoir of frames, as JUCE keeps one.
    ComPtr<IAudioCaptureClient> capture;
    std::vector<unsigned char> reservoir;
    Fifo queue;
    int xruns = 0;
    // An output's.
    ComPtr<IAudioRenderClient> render;

    Endpoint (ComPtr<IMMDevice> d, Mode m, bool isInput) : device (std::move (d)), mode (m), input (isInput)
    {
        event = CreateEvent (nullptr, false, false, nullptr);
        auto c = makeClient();
        if (c == nullptr) return;
        auto format = mixFormat (c.Get());
        if (! format) return;
        defaultNumChannels = maxNumChannels = format->Format.nChannels;
        defaultSampleRate = format->Format.nSamplesPerSec;
        rates.push_back (defaultSampleRate);
        defaultMask = format->dwChannelMask;
        if (isExclusive (mode))
            if (auto f = findFormat (c.Get(), defaultNumChannels, defaultSampleRate)) format = f;
        queryBufferSizes (*format, c.Get());
        queryRates (*format, c.Get());
        maxNumChannels = queryMaxChannels (c.Get());
    }

    ~Endpoint()
    {
        close();
        if (event != nullptr) CloseHandle (event);
    }

    bool ok() const { return defaultBufferSize > 0 && defaultSampleRate > 0; }

    ComPtr<IAudioClient> makeClient() const
    {
        ComPtr<IAudioClient> c;
        if (device != nullptr) device->Activate (__uuidof (IAudioClient), CLSCTX_INPROC_SERVER, nullptr, (void**) c.GetAddressOf());
        return c;
    }

    static std::optional<WAVEFORMATEXTENSIBLE> mixFormat (IAudioClient* c)
    {
        WAVEFORMATEX* mix = nullptr;
        if (FAILED (c->GetMixFormat (&mix))) return {};
        WAVEFORMATEXTENSIBLE f {};
        copyFormat (f, mix);
        CoTaskMemFree (mix);
        return f;
    }

    void queryBufferSizes (WAVEFORMATEXTENSIBLE format, IAudioClient* c)
    {
        if (isLowLatency (mode))
        {
            ComPtr<IAudioClient3> c3;
            if (SUCCEEDED (c->QueryInterface (__uuidof (IAudioClient3), (void**) c3.GetAddressOf())))
            {
                UINT32 def = 0, fundamental = 0, least = 0, most = 0;
                if (SUCCEEDED (c3->GetSharedModeEnginePeriod ((WAVEFORMATEX*) &format, &def, &fundamental, &least, &most)))
                {
                    minBufferSize = (int) least;
                    defaultBufferSize = (int) def;
                    lowLatencyMax = (int) most;
                    lowLatencyMultiple = (int) fundamental;
                }
            }
            return;
        }
        REFERENCE_TIME def = 0, least = 0;
        if (FAILED (c->GetDevicePeriod (&def, &least))) return;
        minBufferSize = refTimeToSamples (least, defaultSampleRate);
        defaultBufferSize = refTimeToSamples (def, defaultSampleRate);
    }

    void queryRates (WAVEFORMATEXTENSIBLE format, IAudioClient* c)
    {
        for (double rate : commonRates)
        {
            if (std::find (rates.begin(), rates.end(), rate) != rates.end()) continue;
            format.Format.nSamplesPerSec = (DWORD) rate;
            format.Format.nAvgBytesPerSec = (DWORD) (format.Format.nSamplesPerSec * format.Format.nChannels * format.Format.wBitsPerSample / 8);
            WAVEFORMATEX* nearest = nullptr;
            if (SUCCEEDED (c->IsFormatSupported (isExclusive (mode) ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED,
                                                 (WAVEFORMATEX*) &format, isExclusive (mode) ? nullptr : &nearest)))
            {
                double r = rate;
                if (nearest != nullptr) r = (double) nearest->nSamplesPerSec;
                if (std::find (rates.begin(), rates.end(), r) == rates.end()) { rates.push_back (r); std::sort (rates.begin(), rates.end()); }
            }
            CoTaskMemFree (nearest);
        }
    }

    std::optional<WAVEFORMATEXTENSIBLE> findFormat (IAudioClient* c, int channels, double rate) const
    {
        for (int ch = channels; ch <= maxNumChannels; ++ch)
        {
            const DWORD mask = ch == defaultNumChannels ? defaultMask : lowestBits (ch);
            for (auto& f : formatsToTry)
                if (auto format = tryFormat (f, c, mode, ch, rate, mask)) return format;
        }
        return {};
    }

    int queryMaxChannels (IAudioClient* c) const
    {
        if (defaultNumChannels >= maxChannelsToQuery) return defaultNumChannels;
        int result = defaultNumChannels;
        for (int ch = maxChannelsToQuery; ch > result; --ch)
            for (double rate : rates)
                for (auto& f : formatsToTry)
                    if (auto format = tryFormat (f, c, mode, ch, rate, lowestBits (ch)))
                        result = std::max ((int) format->Format.nChannels, result);
        return result;
    }

    DWORD streamFlags() const { return eventCallback | (convertsRate (mode) ? (autoConvertPcm | srcDefaultQuality) : 0); }

    bool initialise (int bufferSize, WAVEFORMATEXTENSIBLE format)
    {
        if (isLowLatency (mode))
        {
            ComPtr<IAudioClient3> c3;
            return SUCCEEDED (client->QueryInterface (__uuidof (IAudioClient3), (void**) c3.GetAddressOf()))
                && SUCCEEDED (c3->InitializeSharedAudioStream (streamFlags(), (UINT32) bufferSize, (WAVEFORMATEX*) &format, nullptr));
        }
        REFERENCE_TIME period = 0, least = 0;
        client->GetDevicePeriod (&period, &least);
        if (isExclusive (mode) && bufferSize > 0) period = std::max (least, samplesToRefTime (bufferSize, format.Format.nSamplesPerSec));
        for (;;)
        {
            const HRESULT hr = client->Initialize (isExclusive (mode) ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED, streamFlags(),
                                                   period, isExclusive (mode) ? period : 0, (WAVEFORMATEX*) &format, nullptr);
            if (SUCCEEDED (hr)) return true;
            if (hr != bufferSizeNotAligned) return false;
            UINT32 frames = 0;
            if (FAILED (client->GetBufferSize (&frames))) return false;
            client = makeClient();
            if (client == nullptr) return false;
            period = samplesToRefTime ((int) frames, format.Format.nSamplesPerSec);
        }
    }

    // The chosen channels (indices) at a rate and size, as JUCE opens them.
    bool open (double rate, const std::vector<int>& chosen, int bufferSize)
    {
        sampleRate = rate;
        channelMaps.clear();
        for (int c : chosen) if (c >= 0 && c < maxNumChannels) channelMaps.push_back (c);
        std::sort (channelMaps.begin(), channelMaps.end());
        numChannels = channelMaps.empty() ? 0 : channelMaps.back() + 1;
        if (numChannels == 0) return true;
        client = makeClient();
        if (client == nullptr) return false;
        auto format = findFormat (client.Get(), numChannels, sampleRate);
        if (! format || ! initialise (bufferSize, *format)) return false;
        actualNumChannels = format->Format.nChannels;
        isFloat = format->Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && format->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        bytesPerSample = format->Format.wBitsPerSample / 8;
        bytesPerFrame = format->Format.nBlockAlign;
        told (4);   // opened: a rate change noticed before this is forgotten
        REFERENCE_TIME latency = 0;
        if (SUCCEEDED (client->GetStreamLatency (&latency))) latencySamples = refTimeToSamples (latency, sampleRate);
        client->GetBufferSize (&actualBufferSize);
        // Told when the session changes.
        if (SUCCEEDED (client->GetService (__uuidof (IAudioSessionControl), (void**) session.GetAddressOf())) && session != nullptr)
        {
            sessionEvents = new SessionEvents (told);
            session->RegisterAudioSessionNotification (sessionEvents);
        }
        if (FAILED (client->SetEventHandle (event))) return false;
        if (input) return SUCCEEDED (client->GetService (__uuidof (IAudioCaptureClient), (void**) capture.GetAddressOf()));
        return SUCCEEDED (client->GetService (__uuidof (IAudioRenderClient), (void**) render.GetAddressOf()));
    }

    void close()
    {
        if (client != nullptr) client->Stop();
        Sleep (5);
        if (session != nullptr && sessionEvents != nullptr) session->UnregisterAudioSessionNotification (sessionEvents);
        if (sessionEvents != nullptr) sessionEvents->Release();
        sessionEvents = nullptr;
        session.Reset();
        capture.Reset();
        render.Reset();
        client.Reset();
        if (event != nullptr) ResetEvent (event);
        reservoir.clear();
        queue.reset (0);
    }

    // Samples to and from floats, as JUCE's converters scale them.
    float sampleAt (const unsigned char* p) const
    {
        if (isFloat) { float f; std::memcpy (&f, p, 4); return f; }
        if (bytesPerSample == 4) { std::int32_t s; std::memcpy (&s, p, 4); return (float) ((double) s / 2147483648.0); }
        if (bytesPerSample == 3) { const auto s = (std::int32_t) ((std::uint32_t) p[0] << 8 | (std::uint32_t) p[1] << 16 | (std::uint32_t) p[2] << 24) >> 8; return (float) s / 8388608.0f; }
        std::int16_t s; std::memcpy (&s, p, 2); return (float) s / 32768.0f;
    }

    void setSample (unsigned char* p, float v) const
    {
        if (isFloat) { std::memcpy (p, &v, 4); return; }
        const double c = v < -1.0f ? -1.0 : v > 1.0f ? 1.0 : (double) v;
        if (bytesPerSample == 4) { const auto s = (std::int32_t) (c * 2147483647.0); std::memcpy (p, &s, 4); return; }
        if (bytesPerSample == 3) { const auto s = (std::int32_t) std::min (8388607.0, std::round (c * 8388608.0)); p[0] = (unsigned char) s; p[1] = (unsigned char) (s >> 8); p[2] = (unsigned char) (s >> 16); return; }
        const auto s = (std::int16_t) std::min (32767.0, std::round (c * 32768.0));
        std::memcpy (p, &s, 2);
    }

    //==========================================================================
    // Input.
    bool startInput (int userBufferSize)
    {
        queue.reset (nextPowerOfTwo ((int) actualBufferSize + userBufferSize));
        reservoir.assign ((size_t) (queue.size * bytesPerFrame), 0);
        xruns = 0;
        if (FAILED (client->Start())) return false;
        BYTE* data = nullptr;
        UINT32 n = 0;
        DWORD flags = 0;
        while (capture->GetBuffer (&data, &n, &flags, nullptr, nullptr) != bufferEmpty) capture->ReleaseBuffer (n);   // what came before
        told (1);
        return true;
    }

    int framesInReservoir() const { return queue.count; }

    void takeFromDevice()
    {
        if (numChannels <= 0) return;
        BYTE* data = nullptr;
        UINT32 n = 0;
        DWORD flags = 0;
        while (SUCCEEDED (capture->GetBuffer (&data, &n, &flags, nullptr, nullptr)) && n > 0)
        {
            if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) != 0) ++xruns;
            if ((int) n > queue.free()) { capture->ReleaseBuffer (0); return; }
            queue.write ((int) n, [&] (int at, int len, int from)
            {
                auto* dst = reservoir.data() + at * bytesPerFrame;
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0) std::memset (dst, 0, (size_t) (len * bytesPerFrame));
                else std::memcpy (dst, data + from * bytesPerFrame, (size_t) (len * bytesPerFrame));
            });
            capture->ReleaseBuffer (n);
        }
    }

    void giveFromReservoir (float* const* dest, int numDest, int bufferSize)
    {
        if ((numChannels <= 0 && bufferSize == 0) || reservoir.empty()) return;
        int offset = std::max (0, bufferSize - queue.count);
        for (int i = 0; i < numDest && offset > 0; ++i) std::fill (dest[i], dest[i] + offset, 0.0f);
        queue.read (std::min (queue.count, bufferSize), [&] (int at, int len, int)
        {
            for (int i = 0; i < numDest; ++i)
            {
                const auto* src = reservoir.data() + at * bytesPerFrame + channelMaps[(size_t) i] * bytesPerSample;
                for (int k = 0; k < len; ++k) dest[i][offset + k] = sampleAt (src + k * bytesPerFrame);
            }
            offset += len;
        });
    }

    //==========================================================================
    // Output.
    int roomToWrite() const
    {
        if (numChannels <= 0) return 0;
        if (! isExclusive (mode))
        {
            UINT32 padding = 0;
            if (SUCCEEDED (client->GetCurrentPadding (&padding))) return (int) actualBufferSize - (int) padding;
        }
        return (int) actualBufferSize;
    }

    bool startOutput()
    {
        const int n = roomToWrite();
        BYTE* data = nullptr;
        if (SUCCEEDED (render->GetBuffer ((UINT32) n, &data))) render->ReleaseBuffer ((UINT32) n, AUDCLNT_BUFFERFLAGS_SILENT);
        if (FAILED (client->Start())) return false;
        told (1);
        return true;
    }

    void give (const float* const* src, int numSrc, int bufferSize, Endpoint* in, const std::atomic<bool>& stopping)
    {
        if (numChannels <= 0) return;
        int offset = 0;
        while (bufferSize > 0)
        {
            if (! isExclusive (mode) && in != nullptr && WaitForSingleObject (in->event, 0) == WAIT_OBJECT_0) in->takeFromDevice();
            const int n = std::min (roomToWrite(), bufferSize);
            if (n == 0)
            {
                if (! stopping.load() && WaitForSingleObject (event, 1000) == WAIT_OBJECT_0) continue;
                break;
            }
            if (isExclusive (mode) && WaitForSingleObject (event, 1000) == WAIT_TIMEOUT) break;
            const int channels = std::min (actualNumChannels, numSrc);
            BYTE* data = nullptr;
            if (SUCCEEDED (render->GetBuffer ((UINT32) n, &data)))
            {
                std::memset (data, 0, (size_t) (n * bytesPerFrame));   // channels not chosen: silence
                for (int i = 0; i < channels; ++i)
                {
                    auto* dst = data + channelMaps[(size_t) i] * bytesPerSample;
                    for (int k = 0; k < n; ++k) setSample (dst + k * bytesPerFrame, src[i][offset + k]);
                }
                render->ReleaseBuffer ((UINT32) n, 0);
            }
            bufferSize -= n;
            offset += n;
        }
    }
};

// The two endpoints by id, as JUCE finds them; false if either asked for isn't usable.
bool makeEndpoints (const std::string& outId, const std::string& inId, Mode mode, std::function<void (bool, int)> told,
                    std::unique_ptr<Endpoint>& out, std::unique_ptr<Endpoint>& in)
{
    auto e = enumerator();
    if (e == nullptr) return false;
    ComPtr<IMMDeviceCollection> all;
    UINT n = 0;
    if (FAILED (e->EnumAudioEndpoints (eAll, DEVICE_STATE_ACTIVE, all.GetAddressOf())) || FAILED (all->GetCount (&n))) return false;
    for (UINT i = 0; i < n; ++i)
    {
        ComPtr<IMMDevice> d;
        if (FAILED (all->Item (i, d.GetAddressOf()))) continue;
        const auto id = idOf (d.Get());
        if (id.empty()) continue;
        const auto flow = flowOf (d.Get());
        if (id == inId && flow == eCapture) in = std::make_unique<Endpoint> (d, mode, true);
        else if (id == outId && flow == eRender) out = std::make_unique<Endpoint> (d, mode, false);
    }
    if (in != nullptr) in->told = [told] (int k) { told (true, k); };
    if (out != nullptr) out->told = [told] (int k) { told (false, k); };
    return (outId.empty() || (out != nullptr && out->ok())) && (inId.empty() || (in != nullptr && in->ok()));
}

// What the pair can do together, as JUCE's device works it out when made.
Description summarise (Endpoint* out, Endpoint* in, Mode mode)
{
    Description d;
    d.ok = true;
    int lowLatencyMax = 0, lowLatencyMultiple = 0;
    if (in != nullptr && out != nullptr)
    {
        d.defaultRate = std::min (in->defaultSampleRate, out->defaultSampleRate);
        d.minBufferSize = std::max (in->minBufferSize, out->minBufferSize);
        d.defaultBufferSize = std::max (in->defaultBufferSize, out->defaultBufferSize);
        if (isLowLatency (mode))
        {
            lowLatencyMax = std::min (in->lowLatencyMax, out->lowLatencyMax);
            lowLatencyMultiple = std::max (in->lowLatencyMultiple, out->lowLatencyMultiple);
        }
        d.rates = in->rates;
        if (convertsRate (mode))
        {
            for (double r : out->rates) if (std::find (d.rates.begin(), d.rates.end(), r) == d.rates.end()) d.rates.push_back (r);
            std::sort (d.rates.begin(), d.rates.end());
        }
        else
            d.rates.erase (std::remove_if (d.rates.begin(), d.rates.end(), [&] (double r)
                           { return std::find (out->rates.begin(), out->rates.end(), r) == out->rates.end(); }), d.rates.end());
    }
    else
    {
        Endpoint* e = in != nullptr ? in : out;
        d.defaultRate = e->defaultSampleRate;
        d.minBufferSize = e->minBufferSize;
        d.defaultBufferSize = e->defaultBufferSize;
        if (isLowLatency (mode)) { lowLatencyMax = e->lowLatencyMax; lowLatencyMultiple = e->lowLatencyMultiple; }
        d.rates = e->rates;
    }
    d.outs = out != nullptr ? out->maxNumChannels : 0;
    d.ins = in != nullptr ? in->maxNumChannels : 0;
    d.outRate = out != nullptr ? out->defaultSampleRate : 0;
    d.inRate = in != nullptr ? in->defaultSampleRate : 0;
    auto add = [&] (int s) { if (std::find (d.bufferSizes.begin(), d.bufferSizes.end(), s) == d.bufferSizes.end()) { d.bufferSizes.push_back (s); std::sort (d.bufferSizes.begin(), d.bufferSizes.end()); } };
    add (d.defaultBufferSize);
    if (mode == Mode::shared) return d;
    if (d.minBufferSize != d.defaultBufferSize) add (d.minBufferSize);
    if (isLowLatency (mode))
    {
        for (int size = d.minBufferSize; size < lowLatencyMax && lowLatencyMultiple > 0;) { size += lowLatencyMultiple; add (size); }
    }
    else
        for (int i = 0, n = 64; i < 40; ++i)
        {
            if (n >= d.minBufferSize && n <= 2048) add (n);
            n += n < 512 ? 32 : n < 1024 ? 64 : 128;
        }
    return d;
}
} // namespace

//==============================================================================
Listing list()
{
    Com com;
    Listing l;
    auto e = enumerator();
    if (e == nullptr) return l;
    auto defaultOf = [&] (EDataFlow flow)
    {
        ComPtr<IMMDevice> d;
        return SUCCEEDED (e->GetDefaultAudioEndpoint (flow, eMultimedia, d.GetAddressOf())) ? idOf (d.Get()) : std::string();
    };
    const auto defaultOut = defaultOf (eRender), defaultIn = defaultOf (eCapture);
    ComPtr<IMMDeviceCollection> all;
    UINT n = 0;
    if (FAILED (e->EnumAudioEndpoints (eAll, DEVICE_STATE_ACTIVE, all.GetAddressOf())) || FAILED (all->GetCount (&n))) return l;
    for (UINT i = 0; i < n; ++i)
    {
        ComPtr<IMMDevice> d;
        if (FAILED (all->Item (i, d.GetAddressOf()))) continue;
        DWORD state = 0;
        if (FAILED (d->GetState (&state)) || state != DEVICE_STATE_ACTIVE) continue;
        const auto id = idOf (d.Get());
        std::string name;
        {
            ComPtr<IPropertyStore> props;
            if (FAILED (d->OpenPropertyStore (STGM_READ, props.GetAddressOf()))) continue;
            PROPVARIANT v;
            PropVariantInit (&v);
            const PROPERTYKEY friendlyName = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
            if (SUCCEEDED (props->GetValue (friendlyName, &v)) && v.vt == VT_LPWSTR) name = utf8 (v.pwszVal);
            PropVariantClear (&v);
        }
        const auto flow = flowOf (d.Get());
        // The default first; the rest in Windows' order.
        if (flow == eRender)
        {
            const bool first = id == defaultOut;
            l.outIds.insert (first ? l.outIds.begin() : l.outIds.end(), id);
            l.outNames.insert (first ? l.outNames.begin() : l.outNames.end(), name);
        }
        else if (flow == eCapture)
        {
            const bool first = id == defaultIn;
            l.inIds.insert (first ? l.inIds.begin() : l.inIds.end(), id);
            l.inNames.insert (first ? l.inNames.begin() : l.inNames.end(), name);
        }
    }
    return l;
}

std::shared_ptr<void> watchDevices (std::function<void()> changed)
{
    struct Watch
    {
        ComPtr<IMMDeviceEnumerator> e;
        DeviceEvents* events = nullptr;
        ~Watch()
        {
            if (e != nullptr && events != nullptr) e->UnregisterEndpointNotificationCallback (events);
            if (events != nullptr) events->Release();
        }
    };
    Com com;
    auto w = std::make_shared<Watch>();
    w->e = enumerator();
    if (w->e == nullptr) return w;
    w->events = new DeviceEvents (std::move (changed));
    w->e->RegisterEndpointNotificationCallback (w->events);
    return w;
}

Description describe (const std::string& outputId, const std::string& inputId, Mode mode)
{
    Com com;
    std::unique_ptr<Endpoint> out, in;
    if (! makeEndpoints (outputId, inputId, mode, [] (bool, int) {}, out, in)) return {};
    return summarise (out.get(), in.get(), mode);
}

//==============================================================================
struct Stream::Impl
{
    enum Flags { flagOpen = 1, flagStarted = 2, flagShutdown = 4, flagInputRateChanged = 8, flagInputActive = 16,
                 flagOutputRateChanged = 32, flagOutputActive = 64 };
    std::unique_ptr<Endpoint> in, out;
    Mode mode = Mode::shared;
    std::atomic<int> flags { 0 };
    std::atomic<bool> stopping { false }, running { false };
    std::thread thread;
    std::mutex callbackLock;
    Callback callback;
    std::function<void (Event, bool)> onEvent;
    double rate = 0;
    int bufferSize = 0, latencyIn = 0, latencyOut = 0;
    std::vector<std::vector<float>> insData, outsData;
    std::vector<const float*> insPtrs;
    std::vector<float*> insWrite, outsPtrs;

    // Session news, as JUCE's device takes it.
    void told (bool byInput, int kind)
    {
        if (kind == 4) flags.fetch_and (~(byInput ? flagInputRateChanged : flagOutputRateChanged));
        else if (kind == 3) flags.fetch_or (byInput ? flagInputRateChanged : flagOutputRateChanged);
        else if (kind == 0) flags.fetch_and (~(byInput ? flagInputActive : flagOutputActive));
        else if (kind == 1) flags.fetch_or (byInput ? flagInputActive : flagOutputActive);
        else if (kind == 2) flags.fetch_or (flagShutdown);
    }

    void run()
    {
        Com com (COINIT_MULTITHREADED);
        DWORD task = 0;
        if (HANDLE h = AvSetMmThreadCharacteristicsW (L"Pro Audio", &task)) AvSetMmThreadPriority (h, AVRT_PRIORITY_NORMAL);
        const int numIns = (int) insWrite.size(), numOuts = (int) outsPtrs.size();
        while (! stopping.load())
        {
            const int f = flags.load();
            if ((f & (flagShutdown | flagOutputRateChanged | flagInputRateChanged)) != 0)
            {
                if (onEvent) onEvent ((f & flagShutdown) != 0 ? Event::gone : Event::rateChanged, (f & flagInputRateChanged) != 0);
                break;
            }
            const bool inActive = (f & flagInputActive) != 0, outActive = (f & flagOutputActive) != 0;
            if (! inActive && ! outActive) { Sleep (1); continue; }
            if (inActive)
            {
                if (out == nullptr)
                {
                    if (WaitForSingleObject (in->event, 1000) == WAIT_TIMEOUT) break;
                    in->takeFromDevice();
                    if (in->framesInReservoir() < bufferSize) continue;
                }
                else if (isExclusive (mode) && WaitForSingleObject (in->event, 0) == WAIT_OBJECT_0)
                    in->takeFromDevice();
                in->giveFromReservoir (insWrite.data(), numIns, bufferSize);
            }
            {
                std::unique_lock<std::mutex> l (callbackLock, std::try_to_lock);
                if (l.owns_lock() && (flags.load() & flagStarted) != 0 && callback)
                    callback (insPtrs.data(), numIns, outsPtrs.data(), numOuts, bufferSize);
                else
                    for (auto* o : outsPtrs) std::fill (o, o + bufferSize, 0.0f);
            }
            if (outActive) out->give (outsPtrs.data(), numOuts, bufferSize, in.get(), stopping);
        }
        running = false;
    }
};

Stream::Stream() : impl (std::make_unique<Impl>()) {}
Stream::~Stream() { close(); }

std::string Stream::open (const std::string& outputId, const std::string& inputId, Mode mode,
                          const std::vector<int>& outs, const std::vector<int>& ins, double rate, int bufferSize)
{
    close();
    Com com;
    auto& m = *impl;
    m.mode = mode;
    m.in.reset();
    m.out.reset();
    auto* self = &m;
    if (! makeEndpoints (outputId, inputId, mode, [self] (bool byInput, int kind) { self->told (byInput, kind); }, m.out, m.in))
        return "The audio device isn't there.";
    const auto d = summarise (m.out.get(), m.in.get(), mode);
    if (d.rates.empty() && m.in != nullptr && m.out != nullptr) return "The input and output devices don't share a common sample rate!";
    m.rate = rate > 0 ? rate : d.defaultRate;
    m.bufferSize = bufferSize <= 0 || mode == Mode::shared ? d.defaultBufferSize : std::max (bufferSize, d.minBufferSize);
    if (m.in != nullptr && ! m.in->open (m.rate, ins, bufferSize)) { close(); return "Couldn't open the input device!"; }
    if (m.out != nullptr && ! m.out->open (m.rate, outs, bufferSize)) { close(); return "Couldn't open the output device!"; }
    if (isExclusive (mode))
    {
        if (m.in != nullptr && m.out != nullptr && m.in->actualBufferSize != m.out->actualBufferSize)
        {
            close();
            return "Couldn't open the output device (buffer size mismatch)";
        }
        m.bufferSize = (int) (m.out != nullptr ? m.out->actualBufferSize : m.in->actualBufferSize);
    }
    // Each chosen channel's buffer, made now, not on the thread.
    const int numIns = m.in != nullptr ? (int) m.in->channelMaps.size() : 0, numOuts = m.out != nullptr ? (int) m.out->channelMaps.size() : 0;
    m.insData.assign ((size_t) std::max (1, numIns), std::vector<float> ((size_t) m.bufferSize + 32, 0.0f));
    m.outsData.assign ((size_t) std::max (1, numOuts), std::vector<float> ((size_t) m.bufferSize + 32, 0.0f));
    m.insPtrs.clear(); m.insWrite.clear(); m.outsPtrs.clear();
    for (int i = 0; i < numIns; ++i) { m.insPtrs.push_back (m.insData[(size_t) i].data()); m.insWrite.push_back (m.insData[(size_t) i].data()); }
    for (int i = 0; i < numOuts; ++i) m.outsPtrs.push_back (m.outsData[(size_t) i].data());
    if (m.in != nullptr) ResetEvent (m.in->event);
    if (m.out != nullptr) ResetEvent (m.out->event);
    m.flags.fetch_and (~(Impl::flagShutdown | Impl::flagInputRateChanged | Impl::flagOutputRateChanged));
    m.stopping = false;
    m.running = true;
    m.thread = std::thread ([this] { impl->run(); });
    Sleep (5);
    if (m.in != nullptr && m.in->client != nullptr)
    {
        m.latencyIn = m.in->latencySamples + m.bufferSize;
        if (! m.in->startInput (m.bufferSize)) { close(); return "Couldn't start the input device!"; }
    }
    if (m.out != nullptr && m.out->client != nullptr)
    {
        m.latencyOut = m.out->latencySamples + m.bufferSize;
        if (! m.out->startOutput()) { close(); return "Couldn't start the output device!"; }
    }
    m.flags.fetch_or (Impl::flagOpen);
    return {};
}

void Stream::start (Callback cb)
{
    if ((impl->flags.load() & Impl::flagOpen) == 0 || ! impl->running.load() || ! cb) return;
    std::lock_guard<std::mutex> l (impl->callbackLock);
    impl->callback = std::move (cb);
    impl->flags.fetch_or (Impl::flagStarted);
}

void Stream::stop()
{
    std::lock_guard<std::mutex> l (impl->callbackLock);   // waits for a block in the callback
    impl->flags.fetch_and (~Impl::flagStarted);
    impl->callback = nullptr;
}

void Stream::close()
{
    auto& m = *impl;
    stop();
    m.stopping = true;
    if (m.in != nullptr) SetEvent (m.in->event);
    if (m.out != nullptr) SetEvent (m.out->event);
    if (m.thread.joinable()) m.thread.join();
    if (m.in != nullptr) m.in->close();
    if (m.out != nullptr) m.out->close();
    m.flags.fetch_and (~Impl::flagOpen);
}

bool Stream::isOpen() const { return (impl->flags.load() & Impl::flagOpen) != 0 && impl->running.load(); }
double Stream::rate() const { return impl->rate; }
int Stream::bufferSize() const { return impl->bufferSize; }
int Stream::inputLatency() const { return impl->latencyIn; }
int Stream::outputLatency() const { return impl->latencyOut; }
int Stream::xruns() const { return impl->in != nullptr ? impl->in->xruns : -1; }
void Stream::onEvent (std::function<void (Event, bool)> f) { impl->onEvent = std::move (f); }

} // namespace kf::wasapi

#endif
