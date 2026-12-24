// kf::app on Windows (decision 0199, layer 7, piece 7; written again for Kalibre, 0201): a
// hidden window that kf's messages are posted to, and the system's message pump.
// docs/framework/app.md.
#include "App.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <ole2.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kf::app
{
namespace
{
constexpr UINT messagesWaiting = WM_USER + 123;          // posted to the hidden window
constexpr ULONG_PTR fromAnotherCopy = 0xc403;            // a WM_COPYDATA's mark: a second copy's line
constexpr const wchar_t* className = L"KalibreAppMessages";

HWND hiddenWindow = nullptr;
std::atomic<bool> quitCame { false };

std::wstring wide (const String& s)
{
    const std::string utf8 = s.toStdString();
    std::wstring w ((size_t) MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0), L'\0');
    if (! w.empty()) MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), w.data(), (int) w.size());
    return w;
}

// Wide text as kf's; a length of -1: to its zero (which isn't kept).
String narrow (const wchar_t* w, int length)
{
    const int bytes = WideCharToMultiByte (CP_UTF8, 0, w, length, nullptr, 0, nullptr, nullptr);
    std::string utf8 ((size_t) (bytes > 0 ? bytes : 0), '\0');
    if (bytes > 0) WideCharToMultiByte (CP_UTF8, 0, w, length, utf8.data(), bytes, nullptr, nullptr);
    if (length < 0 && ! utf8.empty() && utf8.back() == '\0') utf8.pop_back();
    return String (utf8);
}

// The hidden window's title once this copy is the first: what a second copy looks for.
std::wstring firstCopysTitle() { return wide (detail::broadcastName()); }

// Every message waiting, at once.
void runWaiting()
{
    std::vector<std::shared_ptr<detail::Item>> waiting;
    detail::takeAll (waiting);
    for (auto& item : waiting) detail::runItem (*item);
}

LRESULT CALLBACK hiddenWindowProc (HWND h, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (h == hiddenWindow && message == messagesWaiting)
    {
        runWaiting();
        return 0;
    }
    if (h == hiddenWindow && message == WM_COPYDATA)
    {
        const auto* data = reinterpret_cast<const COPYDATASTRUCT*> (lParam);
        if (data != nullptr && data->dwData == fromAnotherCopy && data->cbData > 0)
        {
            const auto line = String::fromUTF8 ((const char*) data->lpData, (int) data->cbData);
            messages::post ([line] { detail::handOn (line); });   // after what's waiting
        }
        return 0;
    }
    return DefWindowProcW (h, message, wParam, lParam);
}

// One of Kalibre's own windows (their classes' names begin so), this hidden one among them.
bool isKalibres (HWND h)
{
    wchar_t name[64] = {};
    if (h == nullptr || GetClassNameW (h, name, 63) == 0) return false;
    return std::wstring (name).rfind (L"Kalibre", 0) == 0;
}

// One of the system's messages, kf's, or Quit; false if none waited and that was asked.
bool handleNext (bool onlyIfWaiting)
{
    MSG m;
    if (onlyIfWaiting && ! PeekMessageW (&m, nullptr, 0, 0, PM_NOREMOVE)) return false;
    if (GetMessageW (&m, nullptr, 0, 0) < 0) return true;   // (an error: nothing to do)
    if (m.message == messagesWaiting && m.hwnd == hiddenWindow)
    {
        runWaiting();
    }
    else if (m.message == WM_QUIT)
    {
        if (auto* app = current()) app->systemRequestedQuit();
    }
    else
    {
        // A click in a plug-in's own window gives it the keys, if Kalibre's had them.
        if ((m.message == WM_LBUTTONDOWN || m.message == WM_RBUTTONDOWN) && ! isKalibres (m.hwnd))
        {
            const auto focus = GetFocus();
            if (focus == nullptr || isKalibres (focus)) SetFocus (m.hwnd);
        }
        TranslateMessage (&m);
        DispatchMessageW (&m);
    }
    return true;
}

struct QuitHere final : detail::Item
{
    void run() override { quitCame = true; }
};

// Every window titled as the first copy's hidden one, but this copy's own.
BOOL CALLBACK collectFirstCopies (HWND h, LPARAM into)
{
    if (h == hiddenWindow) return TRUE;
    wchar_t title[128] = {};
    GetWindowTextW (h, title, 127);
    if (firstCopysTitle() == title) reinterpret_cast<std::vector<HWND>*> (into)->push_back (h);
    return TRUE;
}

void runLoop (int milliseconds)   // < 0: until quit
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! quitCame)
    {
        if (! handleNext (milliseconds >= 0)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        if (milliseconds >= 0 && std::chrono::steady_clock::now() >= until) break;
    }
}
} // namespace

void system::start (int, const char*[])
{
    // Once: a second start changes nothing, so a test needn't know who began the loop.
    static bool started = false;
    if (std::exchange (started, true)) return;
    (void) OleInitialize (nullptr);   // for drag and drop and the clipboard
    WNDCLASSEXW c {};
    c.cbSize = sizeof (c);
    c.lpfnWndProc = hiddenWindowProc;
    c.hInstance = GetModuleHandleW (nullptr);
    c.lpszClassName = className;
    RegisterClassExW (&c);
    // A top-level window never shown (not a message-only one, which a second copy couldn't
    // find by its title; it's given one in listenForBroadcasts).
    hiddenWindow = CreateWindowExW (0, className, L"", 0, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);
}

// Windows' own command line, after the program's name (which may be in quotes) and the
// spaces after it.
String system::commandLine (int, const char*[])
{
    const wchar_t* line = GetCommandLineW();
    for (bool quoted = false; *line != 0; ++line)
    {
        if (*line == L'"') quoted = ! quoted;
        else if (*line == L' ' && ! quoted) break;
    }
    while (*line == L' ' || *line == L'\t') ++line;
    return narrow (line, -1).trimEnd();
}

void system::wake()
{
    if (hiddenWindow != nullptr) PostMessageW (hiddenWindow, messagesWaiting, 0, 0);
}

void system::runUntilQuit() { runLoop (-1); }
void system::runFor (int milliseconds) { runLoop (milliseconds); }

// Quit after what's waiting.
bool system::messageOpen() { return false; }

void system::stop()
{
    if (detail::push (std::make_shared<QuitHere>())) wake();
}

void system::unstop() { quitCame = false; }

bool system::watch (int, std::function<void (int)>) { return false; }
void system::unwatch (int) {}

void setDockIconVisible (bool) {}

// A second copy to the first: its line copied to each first copy's hidden window, the
// last found first.
void detail::broadcast (const String& message)
{
    std::vector<HWND> firsts;
    EnumWindows (collectFirstCopies, (LPARAM) &firsts);
    const std::string bytes = message.toStdString();
    for (auto it = firsts.rbegin(); it != firsts.rend(); ++it)
    {
        COPYDATASTRUCT data {};
        data.dwData = fromAnotherCopy;
        data.cbData = (DWORD) bytes.size();
        data.lpData = (void*) bytes.data();
        DWORD_PTR answer = 0;
        SendMessageTimeoutW (*it, WM_COPYDATA, (WPARAM) hiddenWindow, (LPARAM) &data, SMTO_BLOCK | SMTO_ABORTIFHUNG, 8000, &answer);
    }
}

void detail::listenForBroadcasts()
{
    if (hiddenWindow != nullptr) SetWindowTextW (hiddenWindow, firstCopysTitle().c_str());   // found from now on
}
} // namespace kf::app
