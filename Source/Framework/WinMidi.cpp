// kf::winmidi: see WinMidi.h and docs/framework/winmidi.md. Lists WinMM's ports by the
// names and identifiers Kalibre has always given them on Windows, so a song's saved
// ports and the musician's chosen ones are found again.
#include "WinMidi.h"

#if defined(_WIN32)

#include "MidiTimed.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <thread>

namespace kf::winmidi
{

namespace
{
constexpr std::size_t maxSysex = 64 * 1024;

std::string utf8 (const wchar_t* w)
{
    if (w == nullptr || *w == 0) return {};
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s ((size_t) std::max (0, n - 1), '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

double secondsNow()
{
    static const double perTick = [] { LARGE_INTEGER f; QueryPerformanceFrequency (&f); return 1.0 / (double) f.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter (&t);
    return (double) t.QuadPart * perTick;
}

// Names made different, in order: the first of a name stays, the later ones become
// "name-2", "name-3" (and a name made so that's already further on is numbered in turn).
void numberDuplicates (std::vector<std::string>& v)
{
    for (std::size_t i = 0; i + 1 < v.size(); ++i)
    {
        auto next = std::find (v.begin() + (std::ptrdiff_t) i + 1, v.end(), v[i]);
        if (next == v.end()) continue;
        const auto original = v[i];
        int number = 1;
        while (next != v.end())
        {
            *next += "-" + std::to_string (++number);
            next = std::find (next + 1, v.end(), original);
        }
    }
}

struct Found
{
    UINT index;
    Port port;
};

template <bool inputs>
std::vector<Found> find()
{
    std::vector<UINT> indices;
    std::vector<std::string> names, ids;
    const UINT n = inputs ? midiInGetNumDevs() : midiOutGetNumDevs();
    for (UINT i = 0; i < n; ++i)
    {
        std::wstring name;
        if constexpr (inputs)
        {
            MIDIINCAPSW caps {};
            if (midiInGetDevCapsW (i, &caps, sizeof (caps)) != MMSYSERR_NOERROR) continue;
            name = caps.szPname;
        }
        else
        {
            MIDIOUTCAPSW caps {};
            if (midiOutGetDevCapsW (i, &caps, sizeof (caps)) != MMSYSERR_NOERROR) continue;
            name = caps.szPname;
        }
        // The driver's interface path, where it says one.
        std::string id;
        ULONG size = 0;
        auto ask = [&] (UINT msg, DWORD_PTR a, DWORD_PTR b)
        {
            if constexpr (inputs) return midiInMessage ((HMIDIIN) (UINT_PTR) i, msg, a, b);
            else return midiOutMessage ((HMIDIOUT) (UINT_PTR) i, msg, a, b);
        };
        if (ask (DRV_QUERYDEVICEINTERFACESIZE, (DWORD_PTR) &size, 0) == MMSYSERR_NOERROR)
        {
            WCHAR path[512] {};
            if (size < std::size (path) && ask (DRV_QUERYDEVICEINTERFACE, (DWORD_PTR) path, sizeof (path)) == MMSYSERR_NOERROR)
                id = utf8 (path);
        }
        indices.push_back (i);
        names.push_back (utf8 (name.c_str()));
        ids.push_back (id.empty() ? names.back() : id);
    }
    numberDuplicates (ids);
    numberDuplicates (names);
    // In the identifiers' order, each once (one the same as another is listed once, the first).
    std::map<std::string, Found> byId;
    for (std::size_t k = 0; k < ids.size(); ++k) byId.emplace (ids[k], Found { indices[k], { names[k], ids[k] } });
    std::vector<Found> result;
    for (auto& [id, f] : byId) result.push_back (f);
    return result;
}

template <bool inputs>
std::vector<Port> portsOf()
{
    std::vector<Port> ports;
    for (auto& f : find<inputs>()) ports.push_back (f.port);
    return ports;
}
} // namespace

std::vector<Port> sources() { return portsOf<true>(); }
std::vector<Port> destinations() { return portsOf<false>(); }
double now() { return secondsNow(); }

std::shared_ptr<void> watchPorts (std::function<void()> changed)
{
    struct Watch
    {
        std::atomic<bool> stopping { false };
        std::thread thread;
        ~Watch() { stopping = true; if (thread.joinable()) thread.join(); }
    };
    auto w = std::make_shared<Watch>();
    w->thread = std::thread ([raw = w.get(), changed = std::move (changed)]
    {
        auto listed = [] { std::string s; for (auto& p : sources()) s += p.identifier + "\n"; s += "|"; for (auto& p : destinations()) s += p.identifier + "\n"; return s; };
        auto last = listed();
        for (int tick = 0; ! raw->stopping.load(); ++tick)
        {
            Sleep (50);
            if (tick % 20 != 19) continue;
            auto now = listed();
            if (now != last) { last = std::move (now); changed(); }
        }
    });
    return w;
}

//==============================================================================
struct Input::Impl
{
    struct Header
    {
        MIDIHDR hdr {};
        std::array<char, 256> data {};
    };
    HMIDIIN handle = nullptr;
    Receive receive;
    std::unique_ptr<std::array<Header, 32>> headers = std::make_unique<std::array<Header, 32>>();
    std::vector<std::uint8_t> sysex = std::vector<std::uint8_t> (maxSysex);
    std::size_t sysexSize = 0;
    bool inSysex = false;
    double startMs = 0;
    std::atomic<bool> closing { false };

    // WinMM's milliseconds since the start, on Kalibre's clock: never later than now,
    // and the start moved back 1 ms whenever one comes more than 2 ms ahead.
    double secondsOf (DWORD_PTR stamp)
    {
        double t = startMs + (double) stamp;
        const double nowMs = secondsNow() * 1000.0;
        if (t > nowMs)
        {
            if (t > nowMs + 2.0) startMs -= 1.0;
            t = nowMs;
        }
        return t * 0.001;
    }

    void shortMessage (DWORD_PTR packed, DWORD_PTR stamp)
    {
        const std::uint8_t bytes[3] { (std::uint8_t) (packed & 0xff), (std::uint8_t) ((packed >> 8) & 0xff), (std::uint8_t) ((packed >> 16) & 0xff) };
        if (bytes[0] < 0x80) return;
        receive (bytes, miditimed::lengthOf (bytes, 3), secondsOf (stamp));
    }

    void longMessage (MIDIHDR* h, DWORD_PTR stamp)
    {
        const auto* b = (const std::uint8_t*) h->lpData;
        const double t = secondsOf (stamp);
        for (DWORD i = 0; i < h->dwBytesRecorded; ++i)
        {
            if (b[i] == 0xf0) { inSysex = true; sysexSize = 0; }
            if (! inSysex) continue;
            if (sysexSize < sysex.size()) sysex[sysexSize++] = b[i];
            if (b[i] == 0xf7)
            {
                inSysex = false;
                receive (sysex.data(), (int) sysexSize, t);
            }
        }
    }

    static void CALLBACK callback (HMIDIIN in, UINT msg, DWORD_PTR instance, DWORD_PTR p1, DWORD_PTR p2)
    {
        auto* self = reinterpret_cast<Impl*> (instance);
        if (msg == MIM_DATA) self->shortMessage (p1, p2);
        else if (msg == MIM_LONGDATA || msg == MIM_LONGERROR)
        {
            auto* h = reinterpret_cast<MIDIHDR*> (p1);
            if (h->dwBytesRecorded > 0) self->longMessage (h, p2);
            if (! self->closing.load())
            {
                h->dwBytesRecorded = 0;
                midiInAddBuffer (in, h, sizeof (MIDIHDR));
            }
        }
    }
};

Input::Input() : impl (std::make_unique<Impl>()) {}
Input::~Input() { close(); }

std::string Input::open (const std::string& identifier, Receive receive)
{
    close();
    auto& m = *impl;
    const auto found = find<true>();
    const auto it = std::find_if (found.begin(), found.end(), [&] (auto& f) { return f.port.identifier == identifier; });
    if (it == found.end()) return "No MIDI input called " + identifier + ".";
    m.receive = std::move (receive);
    m.closing = false;
    if (midiInOpen (&m.handle, it->index, (DWORD_PTR) &Impl::callback, (DWORD_PTR) &m, CALLBACK_FUNCTION) != MMSYSERR_NOERROR)
    {
        m.handle = nullptr;
        return "Couldn't open MIDI input " + it->port.name + ".";
    }
    for (auto& h : *m.headers)
    {
        h.hdr = {};
        h.hdr.lpData = h.data.data();
        h.hdr.dwBufferLength = (DWORD) h.data.size();
        midiInPrepareHeader (m.handle, &h.hdr, sizeof (MIDIHDR));
        midiInAddBuffer (m.handle, &h.hdr, sizeof (MIDIHDR));
    }
    m.startMs = secondsNow() * 1000.0;
    if (midiInStart (m.handle) != MMSYSERR_NOERROR) { close(); return "Couldn't start MIDI input " + it->port.name + "."; }
    return {};
}

void Input::close()
{
    auto& m = *impl;
    if (m.handle == nullptr) return;
    m.closing = true;
    midiInReset (m.handle);   // hands back every buffer
    midiInStop (m.handle);
    for (auto& h : *m.headers)
        for (int i = 0; i < 10 && midiInUnprepareHeader (m.handle, &h.hdr, sizeof (MIDIHDR)) == MIDIERR_STILLPLAYING; ++i) Sleep (20);
    midiInClose (m.handle);
    m.handle = nullptr;
}

bool Input::isOpen() const { return impl->handle != nullptr; }

//==============================================================================
struct Output::Impl
{
    HMIDIOUT handle = nullptr;
    std::unique_ptr<miditimed::Sender> timed;
    MIDIHDR hdr {};
    std::vector<char> storage;
    std::mutex sending;   // the timed thread and a message sent now

    void sendNow (const std::uint8_t* bytes, int size)
    {
        std::lock_guard<std::mutex> l (sending);
        if (handle == nullptr) return;
        for (int at = 0; at < size;)
        {
            const int len = miditimed::lengthOf (bytes + at, size - at);
            const auto* b = bytes + at;
            if (len > 3 || b[0] == 0xf0)
            {
                // A long message: handed over, then waited for (5 s at most).
                storage.assign ((const char*) b, (const char*) b + len);
                hdr = {};
                hdr.lpData = storage.data();
                hdr.dwBufferLength = hdr.dwBytesRecorded = (DWORD) storage.size();
                if (midiOutPrepareHeader (handle, &hdr, sizeof (MIDIHDR)) == MMSYSERR_NOERROR)
                {
                    if (midiOutLongMsg (handle, &hdr, sizeof (MIDIHDR)) == MMSYSERR_NOERROR)
                    {
                        const DWORD start = GetTickCount(), timeout = 5000 + (DWORD) storage.size();
                        while ((hdr.dwFlags & MHDR_DONE) == 0 && GetTickCount() - start < timeout) Sleep (1);
                    }
                    if (midiOutUnprepareHeader (handle, &hdr, sizeof (MIDIHDR)) == MIDIERR_STILLPLAYING)
                    {
                        midiOutReset (handle);
                        midiOutUnprepareHeader (handle, &hdr, sizeof (MIDIHDR));
                    }
                }
            }
            else
                midiOutShortMsg (handle, (DWORD) b[0] | (len > 1 ? (DWORD) b[1] << 8 : 0) | (len > 2 ? (DWORD) b[2] << 16 : 0));
            at += len;
        }
    }
};

Output::Output() : impl (std::make_unique<Impl>()) {}
Output::~Output() { close(); }

std::string Output::open (const std::string& identifier)
{
    close();
    auto& m = *impl;
    const auto found = find<false>();
    const auto it = std::find_if (found.begin(), found.end(), [&] (auto& f) { return f.port.identifier == identifier; });
    if (it == found.end()) return "No MIDI output called " + identifier + ".";
    if (midiOutOpen (&m.handle, it->index, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
    {
        m.handle = nullptr;
        return "Couldn't open MIDI output " + it->port.name + ".";
    }
    m.storage.reserve (maxSysex);
    m.timed = std::make_unique<miditimed::Sender> ([this] (const std::uint8_t* b, int n) { impl->sendNow (b, n); }, &secondsNow);
    return {};
}

void Output::close()
{
    auto& m = *impl;
    m.timed.reset();
    if (m.handle != nullptr) midiOutClose (m.handle);
    m.handle = nullptr;
}

bool Output::isOpen() const { return impl->handle != nullptr; }

void Output::send (const std::uint8_t* bytes, int size, double seconds)
{
    auto& m = *impl;
    if (m.handle == nullptr) return;
    if (seconds <= 0) { m.sendNow (bytes, size); return; }
    for (int at = 0; at < size;)
    {
        const int len = miditimed::lengthOf (bytes + at, size - at);
        m.timed->push (bytes + at, len, seconds);
        at += len;
    }
}

} // namespace kf::winmidi

#endif
