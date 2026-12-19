/*
    OwnFilePanelsWin.cpp: Windows' own Open and Save panels, made by Kalibre
    (stage 6, 0199 layer 5), set as JUCE's FileChooser set them
    (juce_FileChooser_windows.cpp, Win32NativeFileChooser without a preview):
    an IFileSaveDialog to save, an IFileOpenDialog otherwise; folders picked,
    the overwrite warning and several set or cleared by the same rules; its
    title; the folder it starts in (the Desktop if that can't be read) and
    the file name suggested; the default extension from the name, else from
    the one kind of file asked for; and one filter, the kinds of file asked
    for (commas as semicolons), both its name and its patterns. Shown on a
    thread of its own, as JUCE's was, so the message thread goes on; over
    Kalibre's active window, which waits meanwhile (JUCE asked for the active
    window on its own thread, where there's none). Cancelled, it's closed as
    JUCE's was: WM_CLOSE to its window, or closed as soon as it tells of one.

    What it sets is worked out on every system (winPanelFor), so the tests
    hold it against JUCE's rules on the Mac too; only the showing is Windows'.

    No JUCE.
*/

#include "OwnFilePanels.h"

#if defined (_WIN32)
 #include "Messages.h"
 #include "Threads.h"

 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shobjidl.h>
 #include <shlobj.h>
 #include <knownfolders.h>
 #include <wrl/client.h>

 #include <atomic>
 #include <memory>
 #include <mutex>

 #pragma comment (lib, "ole32.lib")
 #pragma comment (lib, "shell32.lib")
 #pragma comment (lib, "user32.lib")
 #pragma comment (lib, "uuid.lib")
#endif

namespace kal::uikf
{
std::vector<kf::String> tokensOf (const kf::String& text, const kf::String& breaks, const kf::String& quotes)
{
    std::vector<kf::String> out;
    if (text.isEmpty()) return out;
    const auto b = breaks.characters(), q = quotes.characters();
    std::u32string piece;
    char32_t quote = 0;
    for (const char32_t c : text.characters())
    {
        if (quote == 0 && b.find (c) != std::u32string::npos)
        {
            out.push_back (kf::String::fromCharacters (piece));
            piece.clear();
            continue;
        }
        if (q.find (c) != std::u32string::npos)
        {
            if (quote == 0) quote = c;
            else if (quote == c) quote = 0;
        }
        piece += c;
    }
    out.push_back (kf::String::fromCharacters (piece));
    return out;
}

namespace
{
// JUCE's getDefaultFileExtension: the suggested name's own, else the one kind of
// file asked for, if it is one ("*.wav": wav; "*" or two kinds: none).
kf::String defaultExtension (const kf::String& fileName, const kf::String& filters)
{
    const auto own = fileName.contains (".") ? fileName.fromLastOccurrenceOf (".", false, false) : kf::String();
    if (own.isNotEmpty()) return own;
    std::vector<kf::String> kinds;
    for (auto& t : tokensOf (filters, ";,", "\"'"))
        if (const auto k = t.trim(); k.isNotEmpty()) kinds.push_back (k);
    if (kinds.size() == 1 && kinds[0].removeCharacters ("*.").isNotEmpty())
        return kinds[0].fromFirstOccurrenceOf (".", false, false);
    return {};
}
} // namespace

WinPanel winPanelFor (const kf::ui::FilePanel& p)
{
    using Kind = kf::ui::FilePanel::Kind;
    // What FilePanels asks JUCE's FileChooser for (flagsFor), read as JUCE's read it:
    // a folder is picked, not saved; the overwrite warning with saving; several, opening.
    WinPanel w;
    w.pickFolders = p.kind == Kind::folder;
    w.save = p.kind == Kind::save;
    w.overwritePrompt = p.kind == Kind::save;
    w.allowMultiselect = p.kind != Kind::save && p.several;
    w.title = p.title;
    // Where it starts: a folder (or a drive's root) as it is; otherwise its folder,
    // and its name suggested.
    if (p.start.isDirectory() || p.start.isRoot())
        w.folder = p.start.getFullPathName();
    else
    {
        w.fileName = p.start.getFileName();
        w.folder = p.start.getParentDirectory().getFullPathName();
    }
    // FileChooser's kinds of file: every file ("*") when none are asked for.
    w.filter = (p.patterns.containsNonWhitespaceChars() ? p.patterns : kf::String ("*")).replaceCharacter (',', ';');
    w.defaultExtension = defaultExtension (w.fileName, w.filter);
    w.fileTypes = ! w.pickFolders;
    return w;
}

std::vector<kf::String> describeWinPanel (const kf::ui::FilePanel& p)
{
    const auto w = winPanelFor (p);
    auto said = [] (bool on) { return kf::String (on ? "set" : "cleared"); };
    std::vector<kf::String> out;
    out.push_back (w.save ? "save dialog" : "open dialog");
    out.push_back ("pick folders: " + said (w.pickFolders));
    out.push_back ("overwrite prompt: " + said (w.overwritePrompt));
    out.push_back ("allow multiselect: " + said (w.allowMultiselect));
    out.push_back ("force preview pane: " + said (false));
    out.push_back ("title: " + w.title);
    out.push_back ("default folder: " + w.folder);
    if (w.folder.isNotEmpty()) out.push_back ("folder: " + w.folder);
    out.push_back ("file name: " + w.fileName);
    if (w.defaultExtension.isNotEmpty()) out.push_back ("default extension: " + w.defaultExtension);
    if (w.fileTypes) out.push_back ("file types: " + w.filter + " = " + w.filter);
    return out;
}

std::u16string winText (const kf::String& s)
{
    std::u16string out;
    for (char32_t c : s.characters())
    {
        if (c >= 0x10000)
        {
            c -= 0x10000;
            out += (char16_t) (0xd800 + (c >> 10));
            out += (char16_t) (0xdc00 + (c & 0x3ff));
        }
        else
            out += (char16_t) c;
    }
    return out;
}

#if defined (_WIN32)
namespace
{
using Microsoft::WRL::ComPtr;

std::wstring wide (const kf::String& s)
{
    const auto u = winText (s);
    return std::wstring (u.begin(), u.end());
}

// What the message thread and the dialog's own thread share.
struct WinShown
{
    std::mutex lock;
    bool cancelled = false;
    HWND dialog = nullptr;   // its window, once it has told of one
};

std::weak_ptr<WinShown>& shownNow() { static std::weak_ptr<WinShown> s; return s; }   // the message thread's

// Told what the dialog does, as JUCE's Events were: its window noted (to close it
// or bring it forward), and the dialog closed at once if it was cancelled meanwhile.
struct Events final : IFileDialogEvents
{
    explicit Events (WinShown& s) : shown (s) {}

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID iid, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        if (iid == __uuidof (IUnknown) || iid == __uuidof (IFileDialogEvents))
        {
            *out = static_cast<IFileDialogEvents*> (this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    // Kept on the stack while the dialog's shown: counted, never deleted here.
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }

    HRESULT STDMETHODCALLTYPE OnFileOk (IFileDialog* d) override { return noted (d); }
    HRESULT STDMETHODCALLTYPE OnFolderChanging (IFileDialog* d, IShellItem*) override { return noted (d); }
    HRESULT STDMETHODCALLTYPE OnFolderChange (IFileDialog* d) override { return noted (d); }
    HRESULT STDMETHODCALLTYPE OnSelectionChange (IFileDialog* d) override { caretAlong(); return noted (d); }
    HRESULT STDMETHODCALLTYPE OnShareViolation (IFileDialog* d, IShellItem*, FDE_SHAREVIOLATION_RESPONSE*) override { return noted (d); }
    HRESULT STDMETHODCALLTYPE OnTypeChange (IFileDialog* d) override { return noted (d); }
    HRESULT STDMETHODCALLTYPE OnOverwrite (IFileDialog* d, IShellItem*, FDE_OVERWRITE_RESPONSE*) override { return noted (d); }

    HRESULT noted (IFileDialog* d)
    {
        HWND hwnd = nullptr;
        ComPtr<IOleWindow> window;
        if (SUCCEEDED (d->QueryInterface (IID_PPV_ARGS (window.GetAddressOf()))) && window != nullptr)
            window->GetWindow (&hwnd);
        std::lock_guard<std::mutex> held (shown.lock);
        if (shown.cancelled) d->Close (S_FALSE);
        else if (hwnd != nullptr) shown.dialog = hwnd;
        return S_OK;
    }

    // JUCE's: Windows shows the start of a long suggested name cut short until the
    // caret has been along it, so it's moved to the end and back once.
    void caretAlong()
    {
        if (caretMoved) return;
        caretMoved = true;
        auto key = [] (WORD vk, bool down)
        {
            INPUT i {};
            i.type = INPUT_KEYBOARD;
            i.ki.wVk = vk;
            i.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
            return i;
        };
        INPUT keys[] = { key (VK_HOME, true), key (VK_HOME, false), key (VK_END, true), key (VK_END, false) };
        SendInput ((UINT) (sizeof (keys) / sizeof (keys[0])), keys, sizeof (INPUT));
    }

    WinShown& shown;
    std::atomic<ULONG> refs { 1 };
    bool caretMoved = false;
};

// Set as JUCE's showDialog set it, in its order; false if Windows refused a step.
bool setUp (IFileDialog& d, const WinPanel& w)
{
    FILEOPENDIALOGOPTIONS options = 0;
    if (FAILED (d.GetOptions (&options))) return false;
    auto bit = [&options] (bool on, FILEOPENDIALOGOPTIONS b) { if (on) options |= b; else options &= ~b; };
    bit (w.pickFolders, FOS_PICKFOLDERS);
    bit (w.overwritePrompt, FOS_OVERWRITEPROMPT);
    bit (w.allowMultiselect, FOS_ALLOWMULTISELECT);
    bit (false, FOS_FORCEPREVIEWPANEON);
    if (FAILED (d.SetOptions (options)) || FAILED (d.SetTitle (wide (w.title).c_str()))) return false;

    // The folder it starts in; the Desktop if that isn't one Windows can read.
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (FAILED (SHParseDisplayName (wide (w.folder).c_str(), nullptr, &pidl, SFGAO_FOLDER, nullptr)))
    {
        PWSTR desktop = nullptr;
        const bool found = SUCCEEDED (SHGetKnownFolderPath (FOLDERID_Desktop, 0, nullptr, &desktop));
        const bool read = found && SUCCEEDED (SHParseDisplayName (desktop, nullptr, &pidl, SFGAO_FOLDER, nullptr));
        CoTaskMemFree (desktop);
        if (! read) return false;
    }
    ComPtr<IShellItem> item;
    SHCreateShellItem (nullptr, nullptr, pidl, item.GetAddressOf());
    CoTaskMemFree (pidl);   // the item keeps its own copy (JUCE's let this one go unfreed)
    if (item != nullptr)
    {
        d.SetDefaultFolder (item.Get());
        if (w.folder.isNotEmpty()) d.SetFolder (item.Get());
    }

    if (FAILED (d.SetFileName (wide (w.fileName).c_str()))) return false;
    if (w.defaultExtension.isNotEmpty() && FAILED (d.SetDefaultExtension (wide (w.defaultExtension).c_str()))) return false;
    const auto filter = wide (w.filter);
    const COMDLG_FILTERSPEC spec[] { { filter.c_str(), filter.c_str() } };
    if (w.fileTypes && FAILED (d.SetFileTypes (1, spec))) return false;
    return true;
}

kf::String pathOf (IShellItem& item)
{
    PWSTR path = nullptr;
    if (item.GetDisplayName (SIGDN_FILESYSPATH, &path) != S_OK || path == nullptr) return {};
    const auto p = kf::String::fromUTF16 (reinterpret_cast<const char16_t*> (path));
    CoTaskMemFree (path);
    return p;
}

// The dialog made, set, shown and read, on the calling thread (COM's, single-threaded).
std::vector<kf::File> shownHere (const WinPanel& w, HWND owner, WinShown& shown)
{
    ComPtr<IFileDialog> dialog;
    ComPtr<IFileOpenDialog> open;
    if (w.save)
    {
        if (FAILED (CoCreateInstance (CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (dialog.GetAddressOf())))) return {};
    }
    else
    {
        if (FAILED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (open.GetAddressOf())))) return {};
        dialog = open;
    }
    if (dialog == nullptr || ! setUp (*dialog.Get(), w)) return {};
    {
        std::lock_guard<std::mutex> held (shown.lock);
        if (shown.cancelled) return {};
    }

    Events events (shown);
    DWORD cookie = 0;
    const bool told = SUCCEEDED (dialog->Advise (&events, &cookie));
    const bool chose = dialog->Show (owner) == S_OK;
    if (told) dialog->Unadvise (cookie);
    {
        std::lock_guard<std::mutex> held (shown.lock);
        shown.dialog = nullptr;
    }
    if (! chose) return {};

    std::vector<kf::File> files;
    if (w.save)
    {
        ComPtr<IShellItem> item;
        if (SUCCEEDED (dialog->GetResult (item.GetAddressOf())) && item != nullptr)
            if (const auto p = pathOf (*item.Get()); p.isNotEmpty()) files.push_back (kf::File (p));
        return files;
    }
    ComPtr<IShellItemArray> items;
    if (FAILED (open->GetResults (items.GetAddressOf())) || items == nullptr) return files;
    DWORD count = 0;
    items->GetCount (&count);
    for (DWORD i = 0; i < count; ++i)
    {
        ComPtr<IShellItem> item;
        if (SUCCEEDED (items->GetItemAt (i, item.GetAddressOf())) && item != nullptr)
            if (const auto p = pathOf (*item.Get()); p.isNotEmpty()) files.push_back (kf::File (p));
    }
    return files;
}
} // namespace

std::function<void()> showWinPanel (const kf::ui::FilePanel& p, void* otherOwner, PanelAnswer answer)
{
    const auto w = winPanelFor (p);
    HWND owner = GetActiveWindow();   // Kalibre's window in front, asked here on the message thread
    if (owner == nullptr) owner = (HWND) otherOwner;
    auto shown = std::make_shared<WinShown>();
    shownNow() = shown;
    auto answered = [shown, answer] (std::vector<kf::File> files)
    {
        kf::messages::post ([shown, answer, files = std::move (files)]
        {
            {
                std::lock_guard<std::mutex> held (shown->lock);
                if (shown->cancelled) return;
            }
            kf::ui::FilePanel::Chosen chosen;
            chosen.files = files;
            if (answer) answer (chosen);
        });
    };
    const bool started = kf::Thread::launch ([w, owner, shown, answered]
    {
        // COM single-threaded on this thread, as JUCE's: the dialog asks it of its thread.
        const bool com = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        auto files = shownHere (w, owner, *shown);
        if (com) CoUninitialize();
        answered (std::move (files));
    });
    if (! started) answered ({});   // no thread: as if cancelled
    return [shown]
    {
        std::lock_guard<std::mutex> held (shown->lock);
        shown->cancelled = true;
        if (shown->dialog != nullptr) PostMessageW (shown->dialog, WM_CLOSE, 0, 0);
    };
}

void frontWinPanel()
{
    auto shown = shownNow().lock();
    if (shown == nullptr) return;
    HWND dialog = nullptr;
    {
        std::lock_guard<std::mutex> held (shown->lock);
        dialog = shown->dialog;
    }
    if (dialog != nullptr) SetForegroundWindow (dialog);
}
#endif
} // namespace kal::uikf
