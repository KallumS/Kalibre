/*
    OwnFilePanels.h: Windows' and Linux's own Open and Save panels, made by
    Kalibre (stage 6, 0199 layer 5), set as JUCE's FileChooser set them.

    Windows (OwnFilePanelsWin.cpp): Windows' own file dialog, IFileOpenDialog
    or IFileSaveDialog, as juce_FileChooser_windows.cpp set it: its options
    (folders, the overwrite warning, several), title, folder, file name,
    default extension and the one filter made from the kinds of file asked
    for; shown on a thread of its own, as JUCE's was, over Kalibre's window.

    Linux (OwnFilePanelsLinux.cpp): the desktop's own, kdialog or zenity, as
    juce_FileChooser_linux.cpp ran them: the one JUCE would pick (kdialog in
    a KDE session or when zenity isn't there), with the same arguments; its
    answer read when it's done, nothing if cancelled; run on a thread of its
    own, so the message thread doesn't wait.

    What each would set is worked out by a plain function that runs on every
    system (describeWinPanel, describeLinuxPanel), so the tests on the Mac
    hold it against JUCE's rules too; only the showing is each system's.

    No JUCE. The message thread only, but for what says otherwise.
*/

#pragma once

#include "FilePanel.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace kal::uikf
{
using PanelAnswer = std::function<void (const kf::ui::FilePanel::Chosen&)>;

// Text cut at any of `breaks` outside quotes, as JUCE's StringArray::addTokens cuts
// it: the quotes kept, an empty piece kept, nothing at all for empty text.
std::vector<kf::String> tokensOf (const kf::String& text, const kf::String& breaks, const kf::String& quotes);

//==============================================================================
// Windows: what the dialog is set to, as JUCE's Win32NativeFileChooser set it.
struct WinPanel
{
    bool save = false;               // IFileSaveDialog; else IFileOpenDialog
    // The options' bits JUCE set or cleared: FOS_PICKFOLDERS, FOS_OVERWRITEPROMPT,
    // FOS_ALLOWMULTISELECT (FOS_FORCEPREVIEWPANEON always cleared: no preview).
    bool pickFolders = false, overwritePrompt = false, allowMultiselect = false;
    kf::String title;
    kf::String folder;               // its default folder, and (if not empty) the one it opens in
    kf::String fileName;
    kf::String defaultExtension;     // none if empty
    bool fileTypes = false;          // one filter, `filter` both its name and its patterns
    kf::String filter;
};
WinPanel winPanelFor (const kf::ui::FilePanel&);
std::vector<kf::String> describeWinPanel (const kf::ui::FilePanel&);   // a line each (tests)
std::u16string winText (const kf::String&);                             // text as the dialog is given it
// Shown at once on a thread of its own, over `owner` (an HWND: Kalibre's active
// window, else this one); answered on the message thread. What it gives back
// closes it, its answer dropped.
std::function<void()> showWinPanel (const kf::ui::FilePanel&, void* owner, PanelAnswer);
void frontWinPanel();   // the one open now brought forward

//==============================================================================
// Linux: what's on the computer, which decides the program and its arguments.
struct LinuxPanelFacts
{
    bool kdialog = false, zenity = false;   // on the PATH, as `which` finds them
    bool kdeSession = false;                // KDE_FULL_SESSION is "true"
    std::array<int, 3> zenityVersion {};    // as `zenity --version` said it; 0.0.0 if it said nothing
    std::uint64_t window = 0;               // the X11 window it's over, 0 for none
};
// What's run: the program and its arguments, as JUCE built them.
struct LinuxPanelCommand
{
    std::vector<kf::String> args;   // args[0] the program
    kf::String folder;              // the folder it runs in; empty: Kalibre's own
    std::uint64_t windowId = 0;     // WINDOWID in its environment (zenity), 0 for none
    bool several = false;           // its answer is several, split at `separator`
    kf::String separator;
};
bool linuxPanelProgramThere();   // kdialog or zenity on the PATH (else JUCE's own drawn browser)
// Read from the computer; slow (runs zenity --version), so not on the message thread.
LinuxPanelFacts linuxPanelFacts (std::uint64_t window);
LinuxPanelCommand linuxPanelCommand (const kf::ui::FilePanel&, const LinuxPanelFacts&);
std::vector<kf::String> describeLinuxPanel (const kf::ui::FilePanel&, const LinuxPanelFacts&);   // a line each (tests)
std::array<int, 3> zenityVersionFrom (const kf::String& said);
kf::ui::FilePanel::Chosen linuxPanelChosen (const kf::String& output, const LinuxPanelCommand&);
// Runs the command (the Mac and Linux) and answers on the message thread with
// what it printed, read as chosen files. What it gives back stops it (the
// program killed), its answer dropped.
std::function<void()> runLinuxPanel (const LinuxPanelCommand&, PanelAnswer);
// The facts read and the panel run, on a thread of its own (Linux).
std::function<void()> showLinuxPanel (const kf::ui::FilePanel&, std::uint64_t window, PanelAnswer);
} // namespace kal::uikf
