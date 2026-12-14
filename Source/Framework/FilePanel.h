/*
    FilePanel.h: an Open or Save panel, Kalibre's own (stage 5b, layer 3, 0197).

    What's asked: open a file (or several), choose a folder (or several), or
    save one, with its title, where it starts and the kinds of file it shows
    ("*.wav;*.aif"). Asked (Source/App/UiJuce.h, uikf::FilePanels), the answer
    is what was chosen, or nothing if the musician cancelled.

    The panel is always the system's own (the Mac's NSOpenPanel and
    NSSavePanel, Windows' file dialog, the desktop's on Linux): on the Mac
    made by Kalibre (OwnFilePanelsMac.mm, 0199), elsewhere through JUCE's
    FileChooser, which asks each system's own; on the Mac placed by
    FilePanelsMac.mm near the top of the screen.

    No JUCE. The message thread only.
*/

#pragma once

#include "Files.h"

#include <vector>

namespace kf::ui
{

struct FilePanel
{
    enum class Kind { open, folder, save };

    Kind kind = Kind::open;
    String title;
    File start;                 // a folder to start in, or (saving) the file suggested
    String patterns;            // "*.wav;*.aif"; empty for every file
    bool several = false;       // more than one file or folder can be chosen (open, folder)

    // What was chosen: nothing if cancelled. JUCE's FileChooser's names.
    struct Chosen
    {
        std::vector<File> files;
        File getResult() const { return files.empty() ? File() : files.front(); }
        const std::vector<File>& getResults() const { return files; }
    };
};

} // namespace kf::ui
