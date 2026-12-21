/*
    kf::ui's system clipboard - see Ui.h. Windows' own here: the words as
    CF_UNICODETEXT, UTF-16 and ended by a zero. The Mac's is ClipboardMac.mm,
    Linux's in WindowLinux.cpp (it shares the windows' connection to the X
    server); a system with neither keeps the words itself.
*/

#include "Ui.h"
#include "BuiltFor.h"

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #pragma comment (lib, "user32.lib")
#endif

namespace kf::ui
{
#if KF_WINDOWS
namespace
{
// The clipboard held open while it's used, and closed after.
class Opened
{
public:
    Opened() : ok (OpenClipboard (nullptr) != 0) {}
    ~Opened() { if (ok) CloseClipboard(); }
    Opened (const Opened&) = delete;
    Opened& operator= (const Opened&) = delete;
    explicit operator bool() const { return ok; }

private:
    bool ok;
};

// Moveable memory holding the words as UTF-16, zeroed past them; null if there's no room.
HGLOBAL wordsIn (const String& t)
{
    // Room for the words and their end, and a character more, all zeroed.
    const auto bytes = t.copyToUTF16 (nullptr, 0) + 2;
    auto h = GlobalAlloc (GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT, bytes + sizeof (WCHAR));
    if (h == nullptr) return nullptr;
    auto* data = static_cast<char16_t*> (GlobalLock (h));
    if (data == nullptr)
    {
        GlobalFree (h);
        return nullptr;
    }
    t.copyToUTF16 (data, bytes);
    GlobalUnlock (h);
    return h;
}

struct WindowsClipboard : Clipboard
{
    void copyText (const String& t) override
    {
        const Opened open;
        if (! open || EmptyClipboard() == 0) return;
        if (auto h = wordsIn (t); h != nullptr && SetClipboardData (CF_UNICODETEXT, h) == nullptr)
            GlobalFree (h);   // the clipboard didn't take it, so it's still Kalibre's to free
    }

    String text() override
    {
        const Opened open;
        if (! open) return {};
        auto h = GetClipboardData (CF_UNICODETEXT);
        if (h == nullptr) return {};
        const auto* data = static_cast<const char16_t*> (GlobalLock (h));
        if (data == nullptr) return {};
        // To the zero that ends them, but never past the memory's own end.
        const auto most = (int) (GlobalSize (h) / sizeof (char16_t));
        int n = 0;
        while (n < most && data[n] != 0) ++n;
        auto out = String::fromUTF16 (data, n);
        GlobalUnlock (h);
        return out;
    }
};
} // namespace

Clipboard& systemClipboard()
{
    static WindowsClipboard c;
    return c;
}
#elif ! KF_MAC && ! (KF_LINUX && KF_HAS_OWN_WINDOW_LINUX)
namespace
{
// No system clipboard: the words kept here, for Kalibre alone.
struct KeptClipboard : Clipboard
{
    String words;
    void copyText (const String& t) override { words = t; }
    String text() override { return words; }
};
} // namespace

Clipboard& systemClipboard()
{
    static KeptClipboard c;
    return c;
}
#endif
} // namespace kf::ui
