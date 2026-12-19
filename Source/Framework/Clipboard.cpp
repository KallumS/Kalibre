/*
    kf::ui's system clipboard - see Ui.h. Windows' own, as JUCE's
    SystemClipboard (juce_Windowing_windows.cpp): the words as CF_UNICODETEXT,
    UTF-16. The Mac's is ClipboardMac.mm, Linux's in WindowLinux.cpp (it
    shares the windows' connection to the X server).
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
struct WindowsClipboard : Clipboard
{
    void copyText (const String& t) override
    {
        if (OpenClipboard (nullptr) == 0) return;
        if (EmptyClipboard() != 0)
        {
            // JUCE's room: the words as UTF-16 and 4 bytes more, and one character more again.
            const auto bytes = t.copyToUTF16 (nullptr, 0) + 2;
            if (auto h = GlobalAlloc (GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT, bytes + sizeof (WCHAR)))
            {
                if (auto* data = static_cast<char16_t*> (GlobalLock (h)))
                {
                    t.copyToUTF16 (data, bytes);
                    GlobalUnlock (h);
                    if (SetClipboardData (CF_UNICODETEXT, h) == nullptr) GlobalFree (h);
                }
                else GlobalFree (h);
            }
        }
        CloseClipboard();
    }

    String text() override
    {
        String out;
        if (OpenClipboard (nullptr) == 0) return out;
        if (auto h = GetClipboardData (CF_UNICODETEXT))
        {
            if (auto* data = static_cast<const char16_t*> (GlobalLock (h)))
            {
                // To its end, or as far as the memory goes (JUCE's: its size in characters).
                const auto most = (int) (GlobalSize (h) / sizeof (char16_t));
                int n = 0;
                while (n < most && data[n] != 0) ++n;
                out = String::fromUTF16 (data, n);
                GlobalUnlock (h);
            }
        }
        CloseClipboard();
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
