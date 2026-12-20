// kf::app on Windows (decision 0199, layer 7, piece 7): a hidden window for
// posted messages and the system's message pump, as JUCE's
// juce_Messaging_windows.cpp and juce_HiddenMessageWindow_windows.h, step for
// step. docs/framework/app.md.
#include "App.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <utility>
#include <windows.h>
#include <ole2.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace kf::app
{
namespace
{
constexpr UINT customMessageID = WM_USER + 123;            // JUCE's
constexpr ULONG_PTR broadcastMagicNumber = 0xc403;         // JUCE's
constexpr const wchar_t* className = L"KalibreAppMessages";

HWND messageWindow = nullptr;
std::atomic<bool> quitReceived { false };                  // JUCE's QuitMessage arrived

std::wstring wide (const String& s)
{
    const std::string u = s.toStdString();
    std::wstring w ((size_t) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0), L'\0');
    if (! w.empty()) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), (int) w.size());
    return w;
}

String narrow (const wchar_t* w, int length)
{
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, length, nullptr, 0, nullptr, nullptr);
    std::string u ((size_t) (n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte (CP_UTF8, 0, w, length, u.data(), n, nullptr, nullptr);
    if (length < 0 && ! u.empty() && u.back() == '\0') u.pop_back();   // the terminator counted with the rest
    return String (u);
}

// The window's title: what a second copy looks for (tied to the folders, App.cpp).
std::wstring windowTitle() { return wide (detail::broadcastName()); }

void dispatchMessages()
{
    std::vector<std::shared_ptr<detail::Item>> items;
    detail::takeAll (items);
    for (auto& item : items) detail::runItem (*item);
}

LRESULT CALLBACK messageWndProc (HWND h, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (h == messageWindow)
    {
        if (message == customMessageID) { dispatchMessages(); return 0; }
        if (message == WM_COPYDATA)
        {
            const auto* data = reinterpret_cast<const COPYDATASTRUCT*> (lParam);
            if (data != nullptr && data->dwData == broadcastMagicNumber && data->cbData > 0)
            {
                const String text = String::fromUTF8 ((const char*) data->lpData, (int) data->cbData);
                messages::post ([text] { detail::handOn (text); });   // as JUCE's BroadcastMessage: after what's queued
            }
            return 0;
        }
    }
    return DefWindowProcW (h, message, wParam, lParam);
}

// One of Kalibre's own windows (Window.cpp's classes), or this hidden one.
bool isKalibreWindow (HWND h)
{
    wchar_t name[64] = {};
    if (h == nullptr || GetClassNameW (h, name, 63) == 0) return false;
    return std::wstring (name).rfind (L"Kalibre", 0) == 0;
}

// JUCE's dispatchNextMessage: one of the system's messages, or kf's, or Quit.
bool dispatchNextMessage (bool returnIfNoPendingMessages)
{
    MSG m;
    if (returnIfNoPendingMessages && ! PeekMessageW (&m, nullptr, 0, 0, PM_NOREMOVE)) return false;
    if (GetMessageW (&m, nullptr, 0, 0) >= 0)
    {
        if (m.message == customMessageID && m.hwnd == messageWindow)
            dispatchMessages();
        else if (m.message == WM_QUIT)
        {
            if (auto* app = current()) app->systemRequestedQuit();
        }
        else
        {
            // A click in a plug-in's own window takes the keys from Kalibre's (JUCE's way).
            if ((m.message == WM_LBUTTONDOWN || m.message == WM_RBUTTONDOWN) && ! isKalibreWindow (m.hwnd))
            {
                const auto focus = GetFocus();
                if (focus == nullptr || isKalibreWindow (focus)) SetFocus (m.hwnd);
            }
            TranslateMessage (&m);
            DispatchMessageW (&m);
        }
    }
    return true;
}

struct QuitItem final : detail::Item
{
    void run() override { quitReceived = true; }
};

BOOL CALLBACK findOthers (HWND h, LPARAM list)
{
    if (h != messageWindow)
    {
        wchar_t title[128] = {};
        GetWindowTextW (h, title, 127);
        if (windowTitle() == title) reinterpret_cast<std::vector<HWND>*> (list)->push_back (h);
    }
    return TRUE;
}
} // namespace

void system::start (int, const char*[])
{
    // Started once: a second start changes nothing, as JUCE's ScopedJuceInitialiser_GUI
    // (numScopedInitInstances), so a test on Kalibre's own loop needn't know who began it.
    static bool started = false;
    if (std::exchange (started, true)) return;
    (void) OleInitialize (nullptr);   // as JUCE's doPlatformSpecificInitialisation
    WNDCLASSEXW c {};
    c.cbSize = sizeof (c);
    c.lpfnWndProc = messageWndProc;
    c.hInstance = GetModuleHandleW (nullptr);
    c.lpszClassName = className;
    RegisterClassExW (&c);
    // A hidden top-level window (not a message-only one: a second copy finds it by its
    // title, given once this copy holds the lock: listenForBroadcasts).
    messageWindow = CreateWindowExW (0, className, L"", 0, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);
}

// JUCE's: Windows' own command line, after the program's name, its spaces skipped.
String system::commandLine (int, const char*[])
{
    const wchar_t* line = GetCommandLineW();
    bool inQuotes = false;
    for (; *line != 0; ++line)
    {
        if (*line == L'"') inQuotes = ! inQuotes;
        else if (*line == L' ' && ! inQuotes) break;
    }
    while (*line == L' ' || *line == L'\t') ++line;
    return narrow (line, -1).trimEnd();
}

void system::wake()
{
    if (messageWindow != nullptr) PostMessageW (messageWindow, customMessageID, 0, 0);
}

void system::runUntilQuit()
{
    while (! quitReceived)
        if (! dispatchNextMessage (false)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
}

void system::runFor (int milliseconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! quitReceived)
    {
        if (! dispatchNextMessage (milliseconds >= 0)) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        if (milliseconds >= 0 && std::chrono::steady_clock::now() >= end) break;
    }
}

// JUCE's stopDispatchLoop: a quit message after what's queued.
void system::stop()
{
    if (detail::push (std::make_shared<QuitItem>())) wake();
}

void setDockIconVisible (bool) {}
void system::unstop() { quitReceived = false; }

bool system::watch (int, std::function<void (int)>) { return false; }
void system::unwatch (int) {}

void detail::broadcast (const String& message)
{
    std::vector<HWND> others;
    EnumWindows (findOthers, (LPARAM) &others);
    const std::string bytes = message.toStdString();
    for (auto it = others.rbegin(); it != others.rend(); ++it)
    {
        COPYDATASTRUCT data {};
        data.dwData = broadcastMagicNumber;
        data.cbData = (DWORD) bytes.size();
        data.lpData = (void*) bytes.data();
        DWORD_PTR result = 0;
        SendMessageTimeoutW (*it, WM_COPYDATA, (WPARAM) messageWindow, (LPARAM) &data, SMTO_BLOCK | SMTO_ABORTIFHUNG, 8000, &result);
    }
}

void detail::listenForBroadcasts()
{
    if (messageWindow != nullptr) SetWindowTextW (messageWindow, windowTitle().c_str());   // found by a second copy from now on
}
} // namespace kf::app
