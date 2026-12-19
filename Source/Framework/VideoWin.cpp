// kf::ui::Video on Windows: Media Foundation's media engine (IMFMediaEngine), in
// place of JUCE's video component (DirectShow with Media Foundation's renderer).
// The engine serves frames (its frame-server mode: no Direct3D needed); each new
// one is copied out through WIC and drawn into the NativeChild's own window, the
// film's shape kept by the view it's in. As JUCE's on Windows: opened at once,
// its length and size known when load returns, a file that can't be opened
// failing then; at its end stopped and put back at the start. Media Foundation
// is looked for when a film is first opened (a Windows without it, such as a
// server's, shows none: available() is false). Video.h, docs/framework/video.md
// (0199 layer 7, piece 6, step 6).
#ifndef _WIN32_WINNT
 #define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <dxgiformat.h>
#include <mfapi.h>
#include <mfmediaengine.h>
#include <wincodec.h>

#include "Video.h"
#include "Messages.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace kf::ui
{
namespace
{
template <typename T>
void release (T*& p)
{
    if (p != nullptr) p->Release();
    p = nullptr;
}

// Media Foundation, opened once: not linked, so Kalibre starts where it isn't there.
struct MediaFoundation
{
    using Startup = HRESULT (WINAPI*) (ULONG, DWORD);
    using CreateAttributes = HRESULT (WINAPI*) (IMFAttributes**, UINT32);
    CreateAttributes createAttributes = nullptr;
    bool started = false;

    MediaFoundation()
    {
        const auto com = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);   // the message thread's (already so, or another kind: either works)
        (void) com;
        if (auto* dll = LoadLibraryW (L"mfplat.dll"))
        {
            auto startup = (Startup) (void*) GetProcAddress (dll, "MFStartup");
            createAttributes = (CreateAttributes) (void*) GetProcAddress (dll, "MFCreateAttributes");
            started = startup != nullptr && createAttributes != nullptr && SUCCEEDED (startup (MF_VERSION, MFSTARTUP_FULL));
        }
    }
    static MediaFoundation& get()
    {
        static MediaFoundation mf;
        return mf;
    }
};

// What the engine tells, on a thread of its own: opened or failed (load waits for one),
// and its end (handled on the message thread).
struct Notify final : public IMFMediaEngineNotify
{
    std::atomic<ULONG> refs { 1 };
    HANDLE settled = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    std::atomic<bool> opened { false }, failed { false };
    std::function<void()> ended;   // set before the engine's made, never changed

    ~Notify() { if (settled != nullptr) CloseHandle (settled); }

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        if (id == __uuidof (IUnknown) || id == __uuidof (IMFMediaEngineNotify))
        {
            *out = static_cast<IMFMediaEngineNotify*> (this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto n = --refs;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE EventNotify (DWORD event, DWORD_PTR, DWORD) override
    {
        switch (event)
        {
            case MF_MEDIA_ENGINE_EVENT_LOADEDMETADATA: opened = true; SetEvent (settled); break;
            case MF_MEDIA_ENGINE_EVENT_ERROR: failed = true; SetEvent (settled); break;
            case MF_MEDIA_ENGINE_EVENT_ENDED: if (ended) kf::messages::post (ended); break;
            default: break;
        }
        return S_OK;
    }
};

const wchar_t* const playerProperty = L"kf.video.player";
} // namespace

struct Video::Player : private kf::Timer
{
    IMFMediaEngine* engine = nullptr;
    Notify* notify = nullptr;
    IWICImagingFactory* wic = nullptr;
    IWICBitmap* frame = nullptr;            // the last frame, as the engine copied it
    int frameWidth = 0, frameHeight = 0;
    std::vector<uint32_t> pixels;           // it, for drawing: BGRA, top row first
    File file;
    std::optional<uint32_t> lastColour;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    HWND hwnd = nullptr;
    WNDPROC oldProc = nullptr;

    ~Player() override
    {
        *alive = false;
        stopTimer();
        detach();
        release (frame);
        release (wic);
    }

    // A new frame, when the engine has one: copied out, its middle noted, drawn.
    void refresh()
    {
        if (engine == nullptr) return;
        LONGLONG at = 0;
        if (engine->OnVideoStreamTick (&at) != S_OK) return;
        DWORD w = 0, h = 0;
        if (FAILED (engine->GetNativeVideoSize (&w, &h)) || w == 0 || h == 0) return;
        if (wic == nullptr && FAILED (CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&wic)))) return;
        if (frame == nullptr || frameWidth != (int) w || frameHeight != (int) h)
        {
            release (frame);
            if (FAILED (wic->CreateBitmap (w, h, GUID_WICPixelFormat32bppBGRA, WICBitmapCacheOnDemand, &frame))) return;
            frameWidth = (int) w;
            frameHeight = (int) h;
        }
        const MFVideoNormalizedRect whole { 0.0f, 0.0f, 1.0f, 1.0f };
        const RECT to { 0, 0, (LONG) w, (LONG) h };
        const MFARGB black { 0, 0, 0, 255 };
        if (FAILED (engine->TransferVideoFrame (frame, &whole, &to, &black))) return;
        IWICBitmapLock* lock = nullptr;
        const WICRect all { 0, 0, (INT) w, (INT) h };
        if (FAILED (frame->Lock (&all, WICBitmapLockRead, &lock))) return;
        UINT stride = 0, size = 0;
        BYTE* data = nullptr;
        if (SUCCEEDED (lock->GetStride (&stride)) && SUCCEEDED (lock->GetDataPointer (&size, &data)) && data != nullptr)
        {
            pixels.resize ((size_t) w * h);
            for (DWORD y = 0; y < h; ++y)
                std::memcpy (pixels.data() + (size_t) y * w, data + (size_t) y * stride, (size_t) w * 4);
            const auto* px = data + (size_t) stride * (h / 2) + 4 * (w / 2);   // B, G, R, A
            lastColour = ((uint32_t) px[3] << 24) | ((uint32_t) px[2] << 16) | ((uint32_t) px[1] << 8) | (uint32_t) px[0];
        }
        lock->Release();
        if (hwnd != nullptr) InvalidateRect (hwnd, nullptr, FALSE);
    }

    void timerCallback() override { refresh(); }

    // Drawn into the NativeChild's own window: the last frame, to its size.
    void paint (HWND h)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint (h, &ps);
        RECT r {};
        GetClientRect (h, &r);
        if (! pixels.empty() && frameWidth > 0 && frameHeight > 0)
        {
            BITMAPINFO info {};
            info.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
            info.bmiHeader.biWidth = frameWidth;
            info.bmiHeader.biHeight = -frameHeight;   // top row first
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode (dc, HALFTONE);
            SetBrushOrgEx (dc, 0, 0, nullptr);
            StretchDIBits (dc, 0, 0, r.right - r.left, r.bottom - r.top, 0, 0, frameWidth, frameHeight,
                           pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        }
        else FillRect (dc, &r, (HBRUSH) GetStockObject (BLACK_BRUSH));
        EndPaint (h, &ps);
    }

    static LRESULT CALLBACK proc (HWND h, UINT message, WPARAM w, LPARAM l)
    {
        auto* p = (Player*) GetPropW (h, playerProperty);
        if (p == nullptr) return DefWindowProcW (h, message, w, l);
        if (message == WM_PAINT) { p->paint (h); return 0; }
        if (message == WM_ERASEBKGND) return 1;
        return CallWindowProcW (p->oldProc, h, message, w, l);
    }

    void attach (HWND h)
    {
        if (h == nullptr || h == hwnd) return;
        detach();
        hwnd = h;
        SetPropW (h, playerProperty, (HANDLE) this);
        oldProc = (WNDPROC) SetWindowLongPtrW (h, GWLP_WNDPROC, (LONG_PTR) &Player::proc);
        InvalidateRect (h, nullptr, FALSE);
    }

    void detach()
    {
        if (hwnd == nullptr) return;
        if (IsWindow (hwnd))
        {
            SetWindowLongPtrW (hwnd, GWLP_WNDPROC, (LONG_PTR) oldProc);
            RemovePropW (hwnd, playerProperty);
        }
        hwnd = nullptr;
        oldProc = nullptr;
    }

    void shut()
    {
        stopTimer();
        if (engine != nullptr) engine->Shutdown();
        release (engine);
        release (notify);
        pixels.clear();
        frameWidth = frameHeight = 0;
        release (frame);
        if (hwnd != nullptr) InvalidateRect (hwnd, nullptr, FALSE);
    }

    void startTicking() { startTimerHz (60); }
};

bool Video::available()
{
    static const bool there = [] {
        if (! MediaFoundation::get().started) return false;
        IMFMediaEngineClassFactory* factory = nullptr;
        const bool made = SUCCEEDED (CoCreateInstance (CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&factory)));
        release (factory);
        return made;
    }();
    return there;
}

Video::Video() : player (std::make_unique<Player>())
{
    onMade = [this] { player->attach ((HWND) handle()); };
    if (handle() != nullptr) player->attach ((HWND) handle());
}

Video::~Video()
{
    close();
    player->detach();   // before NativeChild's own window goes
}

Result Video::load (const File& f)
{
    close();
    const auto path = f.getFullPathName();
    const Result couldnt = Result::fail ("Couldn't open movie");
    if (path.isEmpty() || ! available()) return couldnt;
    auto& mf = MediaFoundation::get();
    IMFMediaEngineClassFactory* factory = nullptr;
    IMFAttributes* attributes = nullptr;
    auto* notify = new Notify();
    std::weak_ptr<bool> alive = player->alive;
    Player* p = player.get();
    // At its end: stopped and back at the start, as JUCE's (EC_COMPLETE).
    notify->ended = [alive, p]
    {
        if (alive.expired() || p->engine == nullptr) return;
        p->engine->Pause();
        p->engine->SetCurrentTime (0.0);
    };
    HRESULT hr = CoCreateInstance (CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&factory));
    if (SUCCEEDED (hr)) hr = mf.createAttributes (&attributes, 2);
    if (SUCCEEDED (hr)) hr = attributes->SetUnknown (MF_MEDIA_ENGINE_CALLBACK, notify);
    if (SUCCEEDED (hr)) hr = attributes->SetUINT32 (MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM);
    if (SUCCEEDED (hr)) hr = factory->CreateInstance (0, attributes, &player->engine);
    release (attributes);
    release (factory);
    player->notify = notify;
    if (FAILED (hr) || player->engine == nullptr) { player->shut(); return couldnt; }

    std::vector<wchar_t> wide (path.copyToUTF16 (nullptr, 0) / 2 + 1, 0);
    path.copyToUTF16 ((char16_t*) wide.data(), wide.size() * sizeof (wchar_t));
    BSTR url = SysAllocString (wide.data());
    hr = url != nullptr ? player->engine->SetSource (url) : E_OUTOFMEMORY;
    if (url != nullptr) SysFreeString (url);
    // Opened at once, as JUCE's: its length and size known when this returns.
    if (SUCCEEDED (hr)) WaitForSingleObject (notify->settled, 10000);
    if (FAILED (hr) || ! notify->opened || notify->failed) { player->shut(); return couldnt; }
    player->engine->SetVolume (1.0);
    player->file = f;
    player->startTicking();
    return Result::ok();
}

void Video::close()
{
    player->shut();
    player->file = File();
    player->lastColour.reset();
}

bool Video::isOpen() const { return player->engine != nullptr; }
File Video::getFile() const { return player->file; }

void Video::play()
{
    if (player->engine != nullptr) player->engine->Play();
}

void Video::stop()
{
    if (player->engine != nullptr) player->engine->Pause();
}

bool Video::isPlaying() const
{
    return player->engine != nullptr && ! player->engine->IsPaused();
}

void Video::setPosition (double seconds)
{
    if (player->engine != nullptr) player->engine->SetCurrentTime (seconds);
}

double Video::getPosition() const
{
    return player->engine != nullptr ? player->engine->GetCurrentTime() : 0.0;
}

double Video::getDuration() const
{
    if (player->engine == nullptr) return 0.0;
    const double d = player->engine->GetDuration();
    return std::isfinite (d) && d > 0.0 ? d : 0.0;
}

Video::Size Video::getNativeSize() const
{
    DWORD w = 0, h = 0;
    if (player->engine != nullptr && SUCCEEDED (player->engine->GetNativeVideoSize (&w, &h))) return { (int) w, (int) h };
    return {};
}

void Video::setVolume (float v)
{
    if (player->engine != nullptr) player->engine->SetVolume ((double) v);
}

float Video::getVolume() const
{
    return player->engine != nullptr ? (float) player->engine->GetVolume() : 0.0f;
}

std::optional<uint32_t> Video::colourShown()
{
    player->refresh();
    return player->lastColour;
}

} // namespace kf::ui
