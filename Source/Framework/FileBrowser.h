/*
    kf::ui::FileBrowser and kf::ui::FileChooserBox - an Open or Save panel drawn
    by Kalibre itself (stage 6, layer 7, decision 0199): on Linux, when neither
    kdialog nor zenity is there to show the desktop's own, as JUCE drew its
    own then.

    They are JUCE's FileBrowserComponent (with its FileListComponent and
    DirectoryContentsList) and FileChooserDialogBox, ported rule for rule
    (juce_FileBrowserComponent.cpp and the rest): the folder's name in a box
    at the top (typed into, or chosen from the places JUCE offered and the
    folders been to), a button up a folder, the folder's files below (folders
    and files sorted as JUCE sorted them, the ones the panel can't choose
    left out, hidden ones too until Ctrl+H), and a box for the file's name;
    a click chooses, a double-click goes into a folder or chooses a file,
    Return in the name box goes where a path typed there says. The box around
    it adds the title, Open or Save and Cancel (Return and Escape), New
    Folder when saving, and asks before a file is written over.

    What differs from JUCE: the folder is read at once, not on a thread a
    piece at a time (what's shown once read is the same); files' own icons
    aren't asked of the desktop (JUCE asked for none on Linux either); the
    size and date are drawn readable in Kalibre's look (JUCE's were dark
    grey on its dark panel).

    No JUCE. The message thread only. docs/framework/file-panel.md.
*/

#pragma once

#include "Controls.h"
#include "Files.h"
#include "Messages.h"
#include "TextBox.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{
class FileBrowser : public View, private ListBoxModel, private Timer
{
public:
    // JUCE's FileBrowserComponent's flags, the same numbers.
    enum Flags
    {
        openMode = 1, saveMode = 2, canSelectFiles = 4, canSelectDirectories = 8, canSelectMultipleItems = 16,
        filenameBoxIsReadOnly = 64, warnAboutOverwriting = 128, doNotClearFileNameOnRootChange = 256
    };

    // The files it lists and lets be chosen: JUCE's WildcardFileFilter ("*.wav;*.aif",
    // case ignored, "*.*" any file), for files and for folders.
    struct Filter
    {
        Filter (const String& filePatterns, const String& folderPatterns);
        bool fileSuits (const File&) const;
        bool folderSuits (const File&) const;
        std::vector<String> files, folders;
    };

    // One listed (JUCE's DirectoryContentsList::FileInfo).
    struct Entry
    {
        String filename;
        std::int64_t size = 0, modified = 0;   // bytes; milliseconds since 1970
        bool isDirectory = false;
    };

    FileBrowser (int flags, const File& initialFileOrDirectory, const Filter*);
    ~FileBrowser() override;

    int getNumSelectedFiles() const;
    File getSelectedFile (int index) const;
    bool currentFileIsValid() const;
    File getHighlightedFile() const;
    void deselectAllFiles();
    bool isSaveMode() const { return (flags & saveMode) != 0; }

    const File& getRoot() const { return currentRoot; }
    void setRoot (const File&);
    void setFileName (const String&);
    void goUp();
    void refresh();
    String getActionVerb() const;   // Open, Save or Choose

    // What it's told: the chosen files changed; a file double-clicked (or Return on it); the folder changed.
    std::function<void()> selectionChanged;
    std::function<void (const File&)> fileDoubleClicked;
    std::function<void (const File&)> rootChanged;

    // Its parts, for the tests and the look.
    ComboBox& pathBox() { return currentPathBox; }
    TextBox& filenameBox() { return nameBox; }
    Button& upButton() { return *goUpButton; }
    ListBox& list() { return fileList; }
    Label& filenameLabel() { return fileLabel; }
    const std::vector<Entry>& entries() const { return files; }
    // A row's words as drawn (JUCE's ItemComponent): its size and when it was changed.
    static String sizeWords (std::int64_t bytes);
    static String timeWords (std::int64_t modifiedMs);
    bool ignoresHiddenFiles() const { return ignoreHidden; }

    // JUCE's roots for the path box: names, and their paths (an empty name a separator).
    static void getRoots (std::vector<String>& names, std::vector<String>& paths);
    // A test's roots in place of the system's (empty: the system's), so the path box shows
    // the same on any computer (JUCE's getRoots is virtual for the same: piece 8's kept answers).
    using Roots = std::function<void (std::vector<String>& names, std::vector<String>& paths)>;
    static Roots& rootsForTests();

    void resized() override;
    bool keyPressed (const Key&) override;
    void themeChanged() override { resized(); }

private:
    struct UpButton;
    int flags;
    const Filter* filter;
    File currentRoot;
    std::vector<File> chosenFiles;
    std::vector<Entry> files;
    bool ignoreHidden = true, wasProcessActive = true;
    ComboBox currentPathBox { "path" };
    TextBox nameBox;
    Label fileLabel { "file:" };
    std::unique_ptr<Button> goUpButton;
    ListBox fileList;
    File lastDirectory, fileWaitingToBeSelected;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    // The folder's list (DirectoryContentsList), read at once.
    void readFolder();
    bool listed (const File&, bool isDirectory) const;
    File fileAt (int row) const;

    // The list (FileListComponent).
    void setSelectedFile (const File&);
    void listChanged();
    int getNumRows() override { return (int) files.size(); }
    String getNameForRow (int row) override { return fileAt (row).getFileName(); }
    void paintListBoxItem (int row, draw::Canvas&, int width, int height, bool chosen) override;
    void listBoxItemClicked (int row, const Mouse&) override;
    void listBoxItemDoubleClicked (int row, const Mouse&) override;
    void selectedRowsChanged (int) override;
    void returnKeyPressed (int row) override;

    bool isFileOrDirSuitable (const File&) const;
    void resetRecentPaths();
    void sendListenerChangeMessage();
    void listSelectionChanged();
    void doubleClicked (const File&);
    void changeFilename();
    void updateSelectedPath();
    void placeLabel();
    void timerCallback() override;
};

// The panel around it (JUCE's FileChooserDialogBox's content): the title and
// instructions, the browser, Open or Save (Return) and Cancel (Escape), and
// New Folder when saving into a folder that's there. `finished` is told once:
// true when chosen (asked first, when saving over a file and asked to warn),
// false when cancelled. What asks the questions (whether to write over a file,
// a new folder's name) is the app's: `ask`.
class FileChooserBox : public View
{
public:
    FileChooserBox (const String& title, const String& instructions, FileBrowser&, bool warnAboutOverwriting);
    ~FileChooserBox() override;

    std::function<void (bool chosen)> finished;
    struct Asked
    {
        String title, message, okText, field;   // field: a text box's label, if one is asked for
    };
    // Shows the question; answers with whether OK was pressed and what was typed.
    std::function<void (const Asked&, std::function<void (bool ok, const String& typed)>)> ask;

    Button& okButton() { return ok; }
    Button& cancelButton() { return cancel; }
    Button& newFolderButton() { return newFolder; }
    FileBrowser& browser() { return chooser; }
    static int defaultWidth() { return 600; }
    static int defaultHeight() { return 500; }

    void paint (draw::Canvas&) override;
    void resized() override;
    bool keyPressed (const Key&) override;

    void okPressed();
    void cancelPressed();
    void createNewFolder();
    void createNewFolderConfirmed (const String& nameFromDialog);
    void selectionChanged();

private:
    FileBrowser& chooser;
    Button ok, cancel, newFolder;
    String titleText, instructions;
    bool warnAboutOverwriting;
    float headerHeight = 0;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace kf::ui
