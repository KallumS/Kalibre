// kf::ui::FileBrowser and FileChooserBox: JUCE's FileBrowserComponent,
// FileListComponent, DirectoryContentsList and FileChooserDialogBox (JUCE 9.0.5,
// AGPLv3), ported rule for rule onto Kalibre's own views. FileBrowser.h says
// what they do and where they differ.

#include "FileBrowser.h"

#include "BuiltFor.h"
#include "Clock.h"
#include "DrawnMenu.h"

#include <algorithm>
#include <cmath>

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace kf::ui
{

// ---- the filter (JUCE's WildcardFileFilter) ----

namespace
{
std::vector<String> parseWildcards (const String& pattern)
{
    // JUCE's: split at ";" and ",", lower case, trimmed, empty ones dropped; "*.*" any file.
    std::vector<String> out;
    const auto lower = pattern.toLowerCase().toStdString();
    std::string piece;
    char quote = 0;
    auto flush = [&]
    {
        auto t = String (piece).trim();
        piece.clear();
        if (t.isEmpty()) return;
        out.push_back (t == "*.*" ? String ("*") : t);
    };
    for (char ch : lower)
    {
        if (quote != 0) { piece += ch; if (ch == quote) quote = 0; continue; }
        if (ch == '"' || ch == '\'') { quote = ch; piece += ch; continue; }
        if (ch == ';' || ch == ',') { flush(); continue; }
        piece += ch;
    }
    flush();
    return out;
}

bool matchesAny (const File& f, const std::vector<String>& wildcards)
{
    const auto name = f.getFileName();
    for (auto& w : wildcards)
        if (matchesWildcard (name, w, true)) return true;
    return false;
}
} // namespace

FileBrowser::Filter::Filter (const String& filePatterns, const String& folderPatterns)
    : files (parseWildcards (filePatterns)), folders (parseWildcards (folderPatterns))
{
}

bool FileBrowser::Filter::fileSuits (const File& f) const { return matchesAny (f, files); }
bool FileBrowser::Filter::folderSuits (const File& f) const { return matchesAny (f, folders); }

// ---- the up button (LookAndFeel_V4's createFileBrowserGoUpButton) ----

struct FileBrowser::UpButton : public Button
{
    UpButton() : Button (String()) { describe (Role::button, "up"); }
    void paint (draw::Canvas& c) override
    {
        Button::paint (c);
        // JUCE's DrawableButton (ImageOnButtonBackground): the image a quarter in
        // from each side, kept square and centred; the arrow drawn as Path::addArrow
        // made it (a line from 50,100 to 50,0, 40 thick, its head 100 wide and 50 long).
        const int w = getWidth(), h = getHeight();
        const int ix = std::max (w / 4, std::min (3, (int) std::lround (w * 0.3f)));
        const int iy = std::max (h / 4, std::min (3, (int) std::lround (h * 0.3f)));
        const draw::Rect r { (float) ix, (float) iy, (float) (w - 2 * ix), (float) (h - 2 * iy) };
        if (r.w <= 0 || r.h <= 0) return;
        const float s = std::min (r.w, r.h) / 100.0f;
        const float x0 = r.x + (r.w - 100.0f * s) * 0.5f, y0 = r.y + (r.h - 100.0f * s) * 0.5f;
        auto at = [&] (float x, float y) { return draw::Point { x0 + x * s, y0 + y * s }; };
        draw::Path p;
        p.startNewSubPath (at (30, 100));
        p.lineTo (at (30, 50));
        p.lineTo (at (0, 50));
        p.lineTo (at (50, 0));
        p.lineTo (at (100, 50));
        p.lineTo (at (70, 50));
        p.lineTo (at (70, 100));
        p.closeSubPath();
        auto* l = lookFor (*this);
        c.setColour (l != nullptr ? l->fileBrowserArrow() : draw::Colour (0x66000000u));
        c.fillPath (p);
    }
};

// ---- FileBrowser (FileBrowserComponent) ----

FileBrowser::FileBrowser (int f, const File& initialFileOrDirectory, const Filter* fileFilter)
    : flags (f), filter (fileFilter), fileList ("Files", this)
{
    describe (Role::group, {});
    String filename;
    if (initialFileOrDirectory == File())
        currentRoot = File::getCurrentWorkingDirectory();
    else if (initialFileOrDirectory.isDirectory())
        currentRoot = initialFileOrDirectory;
    else
    {
        chosenFiles.push_back (initialFileOrDirectory);
        currentRoot = initialFileOrDirectory.getParentDirectory();
        filename = initialFileOrDirectory.getFileName();
    }
    lastDirectory = currentRoot;

    // FileListComponent: a list with an outline, several chosen if asked; a row
    // chosen as JUCE's ItemComponent chose it (on the press, as by a let-go).
    fileList.setOutlineThickness (1);
    fileList.setRowSelectedOnMouseDown (false);
    if ((flags & canSelectMultipleItems) != 0) fileList.setMultipleSelectionEnabled (true);
    add (fileList);

    add (currentPathBox);
    currentPathBox.setEditableText (true);
    resetRecentPaths();
    currentPathBox.onChange = [this] { updateSelectedPath(); };

    add (nameBox);
    nameBox.setSelectAllWhenFocused (true);
    nameBox.setText (filename, false);
    nameBox.onTextChange = [this] { sendListenerChangeMessage(); };
    nameBox.onReturnKey = [this] { changeFilename(); };
    nameBox.onFocusLost = [this] { if (! isSaveMode()) listSelectionChanged(); };
    nameBox.setReadOnly ((flags & (filenameBoxIsReadOnly | canSelectMultipleItems)) != 0);

    // JUCE's Label's own font, 15 high (JUCE's kind of height: its points from the
    // typeface, placeLabel), set again as it's placed, once the app's measurer is there.
    fileLabel.setFont (draw::ofHeight (15.0f));
    add (fileLabel);

    goUpButton = std::make_unique<UpButton>();
    add (*goUpButton);
    goUpButton->onClick = [this] { goUp(); };
    goUpButton->setTooltip ("Go up to parent directory");

    // The folder read as JUCE's list first read it (setDirectory), then setRoot.
    readFolder();
    setRoot (currentRoot);
    if (filename.isNotEmpty()) setFileName (filename);
    startTimer (2000);
}

FileBrowser::~FileBrowser()
{
    *alive = false;
    stopTimer();
}

int FileBrowser::getNumSelectedFiles() const
{
    if (chosenFiles.empty() && currentFileIsValid()) return 1;
    return (int) chosenFiles.size();
}

File FileBrowser::getSelectedFile (int index) const
{
    if ((flags & canSelectDirectories) != 0 && nameBox.getText().isEmpty()) return currentRoot;
    if (! nameBox.isReadOnly()) return currentRoot.getChildFile (nameBox.getText());
    return index >= 0 && index < (int) chosenFiles.size() ? chosenFiles[(size_t) index] : File();
}

bool FileBrowser::currentFileIsValid() const
{
    const auto f = getSelectedFile (0);
    if ((flags & canSelectDirectories) == 0 && f.isDirectory()) return false;
    return isSaveMode() || f.exists();
}

File FileBrowser::getHighlightedFile() const { return fileAt (fileList.getSelectedRow (0)); }
void FileBrowser::deselectAllFiles() { fileList.deselectAllRows(); }

bool FileBrowser::isFileOrDirSuitable (const File& f) const
{
    if (f.isDirectory())
        return (flags & canSelectDirectories) != 0 && (filter == nullptr || filter->folderSuits (f));
    return (flags & canSelectFiles) != 0 && f.exists() && (filter == nullptr || filter->fileSuits (f));
}

// What the list holds (DirectoryContentsList, with the browser as its filter):
// folders all, files only those the browser can choose.
bool FileBrowser::listed (const File& f, bool isDirectory) const
{
    if (isDirectory) return true;
    return (flags & canSelectFiles) != 0 && (filter == nullptr || filter->fileSuits (f));
}

void FileBrowser::readFolder()
{
    files.clear();
    if (currentRoot.isDirectory())
    {
        const int what = File::findFilesAndDirectories | (ignoreHidden ? (int) File::ignoreHiddenFiles : 0);
        currentRoot.findChildFiles (what, false, "*", File::FollowSymlinks::yes, [this] (const File::Found& found)
        {
            if (listed (found.file, found.isDirectory))
            {
                const auto name = found.file.getFileName();
                const bool known = std::any_of (files.begin(), files.end(), [&] (const Entry& e) { return e.filename == name; });
                if (! known) files.push_back ({ name, found.size, found.modified, found.isDirectory });
            }
            return true;
        });
        std::stable_sort (files.begin(), files.end(), [] (const Entry& a, const Entry& b)
        {
           #if KF_WINDOWS
            if (a.isDirectory != b.isDirectory) return a.isDirectory;
           #endif
            return a.filename.compareNatural (b.filename) < 0;
        });
    }
    listChanged();
}

File FileBrowser::fileAt (int row) const
{
    return row >= 0 && row < (int) files.size() ? currentRoot.getChildFile (files[(size_t) row].filename) : File();
}

void FileBrowser::setRoot (const File& newRootDirectory)
{
    bool callListeners = false;
    const bool another = currentRoot != newRootDirectory;
    if (another)
    {
        callListeners = true;
        fileList.setVerticalPosition (0);
        auto path = newRootDirectory.getFullPathName();
        if (path.isEmpty()) path = File::getSeparatorString();
        std::vector<String> rootNames, rootPaths;
        getRoots (rootNames, rootPaths);
        const bool aRoot = std::any_of (rootPaths.begin(), rootPaths.end(), [&] (const String& p) { return p.equalsIgnoreCase (path); });
        if (! aRoot)
        {
            bool alreadyListed = false;
            for (int i = currentPathBox.getNumItems(); --i >= 0;)
                if (currentPathBox.getItemText (i).equalsIgnoreCase (path)) { alreadyListed = true; break; }
            if (! alreadyListed) currentPathBox.addItem (path, currentPathBox.getNumItems() + 2);
        }
    }
    currentRoot = newRootDirectory;
    if (another) readFolder();   // JUCE's list reads a folder again only when it's another

    auto currentRootName = currentRoot.getFullPathName();
    if (currentRootName.isEmpty()) currentRootName = File::getSeparatorString();
    currentPathBox.setText (currentRootName, ComboBox::Notify::none);
    goUpButton->setEnabled (currentRoot.getParentDirectory().isDirectory() && currentRoot.getParentDirectory() != currentRoot);
    if (callListeners && rootChanged)
    {
        auto watch = alive;
        rootChanged (currentRoot);
        if (! *watch) return;
    }
}

void FileBrowser::setFileName (const String& newName)
{
    nameBox.setText (newName, true);
    setSelectedFile (currentRoot.getChildFile (newName));
}

void FileBrowser::resetRecentPaths()
{
    currentPathBox.clear (ComboBox::Notify::none);
    std::vector<String> rootNames, rootPaths;
    getRoots (rootNames, rootPaths);
    for (int i = 0; i < (int) rootNames.size(); ++i)
    {
        if (rootNames[(size_t) i].isEmpty()) currentPathBox.addSeparator();
        else currentPathBox.addItem (rootNames[(size_t) i], i + 1);
    }
    currentPathBox.addSeparator();
}

void FileBrowser::goUp() { setRoot (getRoot().getParentDirectory()); }

void FileBrowser::refresh() { readFolder(); }

String FileBrowser::getActionVerb() const
{
    return isSaveMode() ? ((flags & canSelectDirectories) != 0 ? String ("Choose") : String ("Save")) : String ("Open");
}

FileBrowser::Roots& FileBrowser::rootsForTests() { static Roots r; return r; }

void FileBrowser::getRoots (std::vector<String>& names, std::vector<String>& paths)
{
    if (auto& test = rootsForTests()) { test (names, paths); return; }
   #if KF_WINDOWS
    // Each drive, with its label (JUCE's isOnHardDisk and getVolumeLabel; "Hard Drive" when it has none).
    auto wide = [] (const String& s)
    {
        const auto& u = s.toStdString();
        const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
        std::wstring w ((size_t) n, L'\0');
        if (n > 0) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
        return w;
    };
    auto narrow = [] (const wchar_t* w)
    {
        const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string u ((size_t) std::max (0, n - 1), '\0');
        if (n > 1) WideCharToMultiByte (CP_UTF8, 0, w, -1, u.data(), n, nullptr, nullptr);
        return String (u);
    };
    for (auto& drive : File::findFileSystemRoots())
    {
        auto name = drive.getFullPathName();
        paths.push_back (name);
        // The drive's root with its backslash (D:\ not D:): Windows' calls want it (JUCE's getDriveFromPath
        // adds it); asked "D:", the label came back only for the drive Kalibre was on (Build 901).
        const auto root = wide (name.length() == 2 && name[1] == ':' ? name + "\\" : name);
        const auto type = GetDriveTypeW (root.c_str());
        if (type != DRIVE_REMOVABLE && type != DRIVE_CDROM && type != DRIVE_REMOTE && type != DRIVE_NO_ROOT_DIR)
        {
            wchar_t label[64] = {};
            if (! GetVolumeInformationW (root.c_str(), label, 64, nullptr, nullptr, nullptr, nullptr, 0)) label[0] = 0;
            auto volume = narrow (label);
            if (volume.isEmpty()) volume = "Hard Drive";
            name += " [" + volume + "]";
        }
        else if (type == DRIVE_CDROM)
            name += " [CD/DVD drive]";
        names.push_back (name);
    }
    paths.push_back ({});
    names.push_back ({});
    paths.push_back (File::getSpecialLocation (File::userDocumentsDirectory).getFullPathName());
    names.push_back ("Documents");
    paths.push_back (File::getSpecialLocation (File::userMusicDirectory).getFullPathName());
    names.push_back ("Music");
    paths.push_back (File::getSpecialLocation (File::userPicturesDirectory).getFullPathName());
    names.push_back ("Pictures");
    paths.push_back (File::getSpecialLocation (File::userDesktopDirectory).getFullPathName());
    names.push_back ("Desktop");
   #elif KF_MAC
    paths.push_back (File::getSpecialLocation (File::userHomeDirectory).getFullPathName());
    names.push_back ("Home folder");
    paths.push_back (File::getSpecialLocation (File::userDocumentsDirectory).getFullPathName());
    names.push_back ("Documents");
    paths.push_back (File::getSpecialLocation (File::userMusicDirectory).getFullPathName());
    names.push_back ("Music");
    paths.push_back (File::getSpecialLocation (File::userPicturesDirectory).getFullPathName());
    names.push_back ("Pictures");
    paths.push_back (File::getSpecialLocation (File::userDesktopDirectory).getFullPathName());
    names.push_back ("Desktop");
    paths.push_back ({});
    names.push_back ({});
    for (auto& volume : File ("/Volumes").findChildFiles (File::findDirectories, false))
        if (volume.isDirectory() && ! volume.getFileName().startsWithChar ('.'))
        {
            paths.push_back (volume.getFullPathName());
            names.push_back (volume.getFileName());
        }
   #else
    paths.push_back ("/");
    names.push_back ("/");
    paths.push_back (File::getSpecialLocation (File::userHomeDirectory).getFullPathName());
    names.push_back ("Home folder");
    paths.push_back (File::getSpecialLocation (File::userDesktopDirectory).getFullPathName());
    names.push_back ("Desktop");
   #endif
}

// LookAndFeel_V4's layoutFileBrowserComponent; the name box's label to its left
// (JUCE's Label::attachToComponent, onLeft).
void FileBrowser::resized()
{
    const int sectionHeight = 22, buttonWidth = 50;
    auto b = localBounds().reduced (20, 5);
    auto top = b.withHeight ((float) sectionHeight);
    b = b.withTrimmedTop ((float) sectionHeight);
    auto bottom = b.withTrimmedTop (b.h - (float) sectionHeight);
    b = b.withHeight (b.h - (float) sectionHeight);
    currentPathBox.setBounds (top.withWidth (top.w - (float) buttonWidth));
    top = top.withTrimmedLeft (top.w - (float) buttonWidth);
    top = top.withTrimmedLeft (6);
    goUpButton->setBounds (top);
    bottom = bottom.withTrimmedLeft (20);
    nameBox.setBounds (bottom);
    fileList.setBounds (b.reduced (0, 10));
    placeLabel();
}

void FileBrowser::placeLabel()
{
    fileLabel.setFont (draw::ofHeight (15.0f));
    const auto font = fileLabel.getFont();
    const auto border = fileLabel.getBorderSize();
    const auto box = nameBox.bounds();
    const int width = std::min ((int) std::lround (draw::measurer().layOut (fileLabel.getText(), font).width + 0.5f) + border.left + border.right,
                                (int) box.x);
    fileLabel.setBounds ({ box.x - (float) width, box.y, (float) width, box.h });
}

bool FileBrowser::keyPressed (const Key& key)
{
   #if KF_LINUX || KF_WINDOWS
    if (key.modifiers().isCommandDown() && (key.code() == 'H' || key.code() == 'h'))
    {
        ignoreHidden = ! ignoreHidden;
        readFolder();
        return true;
    }
   #else
    (void) key;
   #endif
    return false;
}

void FileBrowser::sendListenerChangeMessage()
{
    if (selectionChanged) selectionChanged();
}

void FileBrowser::listSelectionChanged()
{
    std::vector<String> newFilenames;
    bool resetChosenFiles = true;
    for (int i = 0; i < fileList.getNumSelectedRows(); ++i)
    {
        const auto f = fileAt (fileList.getSelectedRow (i));
        if (isFileOrDirSuitable (f))
        {
            if (resetChosenFiles) { chosenFiles.clear(); resetChosenFiles = false; }
            chosenFiles.push_back (f);
            newFilenames.push_back (f.getRelativePathFrom (getRoot()));
        }
    }
    if (! newFilenames.empty())
    {
        String joined;
        for (size_t i = 0; i < newFilenames.size(); ++i) joined += (i > 0 ? ", " : "") + newFilenames[i];
        nameBox.setText (joined, false);
    }
    sendListenerChangeMessage();
}

void FileBrowser::doubleClicked (const File& f)
{
    if (f.isDirectory())
    {
        setRoot (f);
        if ((flags & canSelectDirectories) != 0 && (flags & doNotClearFileNameOnRootChange) == 0) nameBox.setText ({});
    }
    else if (fileDoubleClicked)
        fileDoubleClicked (f);
}

void FileBrowser::changeFilename()
{
    const auto text = nameBox.getText();
    if (text.containsChar (File::getSeparatorChar()))
    {
        const auto f = currentRoot.getChildFile (text);
        if (f.isDirectory())
        {
            setRoot (f);
            chosenFiles.clear();
            if ((flags & doNotClearFileNameOnRootChange) == 0) nameBox.setText ({});
        }
        else
        {
            setRoot (f.getParentDirectory());
            chosenFiles.clear();
            chosenFiles.push_back (f);
            nameBox.setText (f.getFileName());
        }
    }
    else
        doubleClicked (getSelectedFile (0));
}

void FileBrowser::updateSelectedPath()
{
    const auto newText = currentPathBox.getText().trim().unquoted();
    if (newText.isEmpty()) return;
    const auto index = currentPathBox.getSelectedId() - 1;
    std::vector<String> rootNames, rootPaths;
    getRoots (rootNames, rootPaths);
    if (index >= 0 && index < (int) rootPaths.size() && rootPaths[(size_t) index].isNotEmpty())
    {
        setRoot (File (rootPaths[(size_t) index]));
        return;
    }
    if (! File::isAbsolutePath (newText)) return;
    File f (newText);
    for (;;)
    {
        if (f.isDirectory()) { setRoot (f); break; }
        if (f.getParentDirectory() == f) break;
        f = f.getParentDirectory();
    }
}

void FileBrowser::timerCallback()
{
    // Read again when Kalibre comes back to the front (JUCE's every 2 s look).
    const auto& sys = DrawnMenu::system();
    const bool isProcessActive = sys.inFront ? sys.inFront() : true;
    if (wasProcessActive != isProcessActive)
    {
        wasProcessActive = isProcessActive;
        if (isProcessActive) refresh();
    }
}

// ---- the list (FileListComponent) ----

void FileBrowser::setSelectedFile (const File& f)
{
    lastDirectory = currentRoot;
    for (int i = (int) files.size(); --i >= 0;)
        if (fileAt (i) == f)
        {
            fileWaitingToBeSelected = File();
            fileList.updateContent();
            fileList.selectRow (i);
            return;
        }
    fileList.deselectAllRows();
    fileWaitingToBeSelected = f;
}

void FileBrowser::listChanged()
{
    fileList.updateContent();
    if (lastDirectory != currentRoot)
    {
        fileWaitingToBeSelected = File();
        lastDirectory = currentRoot;
        fileList.deselectAllRows();
    }
    if (fileWaitingToBeSelected != File()) setSelectedFile (fileWaitingToBeSelected);
    repaint();
}

String FileBrowser::sizeWords (std::int64_t bytes)
{
    return File::descriptionOfSizeInBytes (bytes);
}

String FileBrowser::timeWords (std::int64_t modifiedMs)
{
    return Time (modifiedMs).formatted ("%d %b '%y %H:%M");
}

void FileBrowser::paintListBoxItem (int row, draw::Canvas& c, int width, int height, bool chosen)
{
    if (row < 0 || row >= (int) files.size()) return;
    const auto& e = files[(size_t) row];
    const auto size = sizeWords (e.size), when = timeWords (e.modified);
    if (auto* l = lookFor (*this)) { l->drawFileBrowserRow (c, (float) width, (float) height, e.filename, size, when, e.isDirectory, chosen); return; }
    Look::drawFileBrowserRowPlain (c, (float) width, (float) height, e.filename, size, when, e.isDirectory, chosen);
}

void FileBrowser::listBoxItemClicked (int, const Mouse&) {}

void FileBrowser::listBoxItemDoubleClicked (int row, const Mouse&) { doubleClicked (fileAt (row)); }

void FileBrowser::selectedRowsChanged (int) { listSelectionChanged(); }

void FileBrowser::returnKeyPressed (int row) { doubleClicked (fileAt (row)); }

// ---- FileChooserBox (FileChooserDialogBox's content) ----

FileChooserBox::FileChooserBox (const String& title, const String& desc, FileBrowser& browser, bool warn)
    : chooser (browser), ok (browser.getActionVerb()), cancel ("Cancel"), newFolder ("New Folder"),
      titleText (title), instructions (desc), warnAboutOverwriting (warn)
{
    describe (Role::dialog, title);
    add (chooser);
    add (ok);
    add (cancel);
    add (newFolder);
    newFolder.setVisible (false);
    ok.onClick = [this] { okPressed(); };
    cancel.onClick = [this] { cancelPressed(); };
    newFolder.onClick = [this] { createNewFolder(); };
    std::weak_ptr<bool> here = alive;
    chooser.selectionChanged = [this, here] { if (! here.expired()) selectionChanged(); };
    chooser.fileDoubleClicked = [this, here] (const File&)
    {
        if (here.expired()) return;
        selectionChanged();
        ok.triggerClick();
    };
    selectionChanged();
}

FileChooserBox::~FileChooserBox()
{
    *alive = false;
    chooser.selectionChanged = nullptr;
    chooser.fileDoubleClicked = nullptr;
}

void FileChooserBox::paint (draw::Canvas& c)
{
    auto* l = lookFor (*this);
    c.setColour (l != nullptr ? l->fileChooserBackground() : draw::Colour (0xffededededu));
    c.fillAll();
    const auto area = localBounds().reduced (6, 6).withHeight (headerHeight);
    if (l != nullptr) { l->drawFileChooserHeader (c, area, titleText, instructions); return; }
    Look::drawFileChooserHeaderPlain (c, area, titleText, instructions);
}

void FileChooserBox::resized()
{
    const int buttonHeight = 26;
    auto* l = lookFor (*this);
    headerHeight = l != nullptr ? l->fileChooserHeaderHeight (titleText, instructions, (float) getWidth() - 12.0f)
                                : Look::fileChooserHeaderHeightPlain (titleText, instructions, (float) getWidth() - 12.0f);
    auto area = localBounds().withTrimmedTop ((float) std::lround (headerHeight) + 10.0f);
    chooser.setBounds (area.withHeight (area.h - (float) buttonHeight - 20.0f));
    area = area.withTrimmedTop (area.h - (float) buttonHeight - 20.0f);
    auto buttonArea = area.reduced (16, 10);
    auto fit = [&] (Button& b)
    {
        return (float) (int) (l != nullptr ? l->buttonWidth (b, (float) buttonHeight) : (float) buttonHeight + 8.0f * (float) b.getButtonText().length());
    };
    const float okWidth = fit (ok);
    // JUCE's: the area taken from the right is 16 wider than the words need, and all of it the button's.
    ok.setBounds ({ buttonArea.x + buttonArea.w - okWidth - 16.0f, buttonArea.y, okWidth + 16.0f, (float) buttonHeight });
    buttonArea = buttonArea.withWidth (buttonArea.w - okWidth - 16.0f - 16.0f);
    const float cancelWidth = fit (cancel);
    cancel.setBounds ({ buttonArea.x + buttonArea.w - cancelWidth, buttonArea.y, cancelWidth, (float) buttonHeight });
    buttonArea = buttonArea.withWidth (buttonArea.w - cancelWidth);
    const float folderWidth = fit (newFolder);
    newFolder.setBounds ({ buttonArea.x, buttonArea.y, folderWidth, (float) buttonHeight });
}

bool FileChooserBox::keyPressed (const Key& key)
{
    // The buttons' keys (JUCE's addShortcut): Return for Open or Save, Escape for Cancel.
    if (key.code() == Key::enter && ! key.modifiers().isAnyKeyDown()) { ok.triggerClick(); return true; }
    if (key.code() == Key::escape) { cancel.triggerClick(); return true; }
    return false;
}

void FileChooserBox::selectionChanged()
{
    ok.setEnabled (chooser.currentFileIsValid());
    newFolder.setVisible (chooser.isSaveMode() && chooser.getRoot().isDirectory());
}

void FileChooserBox::okPressed()
{
    if (warnAboutOverwriting && chooser.isSaveMode() && chooser.getSelectedFile (0).exists() && ask)
    {
        Asked q;
        q.title = "File already exists";
        q.message = "There's already a file called: " + chooser.getSelectedFile (0).getFullPathName()
                  + "\n\nAre you sure you want to overwrite it?";
        q.okText = "Overwrite";
        std::weak_ptr<bool> here = alive;
        ask (q, [this, here] (bool yes, const String&) { if (! here.expired() && yes && finished) finished (true); });
        return;
    }
    if (finished) finished (true);
}

void FileChooserBox::cancelPressed()
{
    if (finished) finished (false);
}

void FileChooserBox::createNewFolder()
{
    if (! chooser.getRoot().isDirectory() || ! ask) return;
    Asked q;
    q.title = "New Folder";
    q.message = "Please enter the name for the folder";
    q.okText = "Create Folder";
    q.field = "Folder Name";
    std::weak_ptr<bool> here = alive;
    ask (q, [this, here] (bool yes, const String& typed) { if (! here.expired() && yes) createNewFolderConfirmed (typed); });
}

void FileChooserBox::createNewFolderConfirmed (const String& nameFromDialog)
{
    const auto name = File::createLegalFileName (nameFromDialog);
    if (name.isEmpty()) return;
    const auto parent = chooser.getRoot();
    if (! parent.getChildFile (name).createDirectory().wasOk() && ask)
    {
        Asked q;
        q.title = "New Folder";
        q.message = "Couldn't create the folder!";
        ask (q, [] (bool, const String&) {});
    }
    chooser.refresh();
}

} // namespace kf::ui
