// kf::ui::FileBrowser and FileChooserBox: an Open or Save panel drawn by Kalibre, on its
// own views. FileBrowser.h says what they do.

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

// ---- the filter: names matched against wildcards ----

namespace
{
// Wildcards split at ";" and "," (not inside quotes), lower case, trimmed, empty ones
// dropped; "*.*" is any file.
std::vector<String> patternsIn (const String& pattern)
{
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
    : files (patternsIn (filePatterns)), folders (patternsIn (folderPatterns))
{
}

bool FileBrowser::Filter::fileSuits (const File& f) const { return matchesAny (f, files); }
bool FileBrowser::Filter::folderSuits (const File& f) const { return matchesAny (f, folders); }

// ---- the up button: an arrow on a button ----

struct FileBrowser::UpButton : public Button
{
    UpButton() : Button (String()) { describe (Role::button, "up"); }
    void paint (draw::Canvas& c) override
    {
        Button::paint (c);
        // An arrow up, a quarter in from each side (at least 3, at most 30%), kept square and
        // centred: in a 100 by 100 square, a stem 40 wide from the bottom to halfway, and a
        // head the square's width from there to the top.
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

// ---- FileBrowser: the folder's name and the way up, its files, the file's name ----

FileBrowser::FileBrowser (int f, const File& initialFileOrDirectory, const Filter* fileFilter)
    : flags (f), filter (fileFilter), rowList ("Files", this)
{
    describe (Role::group, {});
    String filename;
    if (initialFileOrDirectory == File())
        shownFolder = File::getCurrentWorkingDirectory();
    else if (initialFileOrDirectory.isDirectory())
        shownFolder = initialFileOrDirectory;
    else
    {
        picked.push_back (initialFileOrDirectory);
        shownFolder = initialFileOrDirectory.getParentDirectory();
        filename = initialFileOrDirectory.getFileName();
    }
    lastFolder = shownFolder;

    // The files: a list with an outline, several chosen if asked; a row chosen as the
    // button's let go, not as it's pressed.
    rowList.setOutlineThickness (1);
    rowList.setRowSelectedOnMouseDown (false);
    if ((flags & canSelectMultipleItems) != 0) rowList.setMultipleSelectionEnabled (true);
    add (rowList);

    add (pathChoice);
    pathChoice.setEditableText (true);
    fillPathChoice();
    pathChoice.onChange = [this] { pathChosen(); };

    add (nameField);
    nameField.setSelectAllWhenFocused (true);
    nameField.setText (filename, false);
    nameField.onTextChange = [this] { tellChosen(); };
    nameField.onReturnKey = [this] { nameReturned(); };
    nameField.onFocusLost = [this] { if (! isSaveMode()) rowsChosen(); };
    nameField.setReadOnly ((flags & (filenameBoxIsReadOnly | canSelectMultipleItems)) != 0);

    // A label's own font, 15 high (as the typeface measures it: draw::ofHeight), set again
    // as it's placed, once the app's measurer is there.
    nameLabel.setFont (draw::ofHeight (15.0f));
    add (nameLabel);

    upButtonView = std::make_unique<UpButton>();
    add (*upButtonView);
    upButtonView->onClick = [this] { goUp(); };
    upButtonView->setTooltip ("Go up to parent directory");

    // The folder read first, then shown (which reads it only if it's another).
    readFolder();
    setRoot (shownFolder);
    if (filename.isNotEmpty()) setFileName (filename);
    startTimer (2000);
}

FileBrowser::~FileBrowser()
{
    *alive = false;
    stopTimer();
}

// None chosen in the list but a name typed that will do: that one.
int FileBrowser::getNumSelectedFiles() const
{
    if (picked.empty() && currentFileIsValid()) return 1;
    return (int) picked.size();
}

// What's chosen: the folder itself when choosing folders and no name is typed; the name
// typed, in the folder, when it can be typed; else what's chosen in the list.
File FileBrowser::getSelectedFile (int index) const
{
    if ((flags & canSelectDirectories) != 0 && nameField.getText().isEmpty()) return shownFolder;
    if (! nameField.isReadOnly()) return shownFolder.getChildFile (nameField.getText());
    return index >= 0 && index < (int) picked.size() ? picked[(size_t) index] : File();
}

bool FileBrowser::currentFileIsValid() const
{
    const auto f = getSelectedFile (0);
    if ((flags & canSelectDirectories) == 0 && f.isDirectory()) return false;
    return isSaveMode() || f.exists();
}

File FileBrowser::getHighlightedFile() const { return fileAt (rowList.getSelectedRow (0)); }
void FileBrowser::deselectAllFiles() { rowList.deselectAllRows(); }

bool FileBrowser::canChoose (const File& f) const
{
    if (f.isDirectory())
        return (flags & canSelectDirectories) != 0 && (filter == nullptr || filter->folderSuits (f));
    return (flags & canSelectFiles) != 0 && f.exists() && (filter == nullptr || filter->fileSuits (f));
}

// What the list holds: every folder, and the files the panel can choose.
bool FileBrowser::listed (const File& f, bool isDirectory) const
{
    if (isDirectory) return true;
    return (flags & canSelectFiles) != 0 && (filter == nullptr || filter->fileSuits (f));
}

// The folder's files (hidden ones only after Ctrl+H), each name once, sorted naturally
// (on Windows, folders first).
void FileBrowser::readFolder()
{
    files.clear();
    if (shownFolder.isDirectory())
    {
        const int what = File::findFilesAndDirectories | (ignoreHidden ? (int) File::ignoreHiddenFiles : 0);
        shownFolder.findChildFiles (what, false, "*", File::FollowSymlinks::yes, [this] (const File::Found& found)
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
    afterRead();
}

File FileBrowser::fileAt (int row) const
{
    return row >= 0 && row < (int) files.size() ? shownFolder.getChildFile (files[(size_t) row].filename) : File();
}

namespace
{
// A folder's path as the path box shows it (the top of the disk as the separator).
String pathShown (const File& f)
{
    auto path = f.getFullPathName();
    return path.isEmpty() ? File::getSeparatorString() : path;
}
} // namespace

// Another folder shown: scrolled to the top, remembered in the path box (if it isn't one
// of the places there already), read, and told. The path box shows it, and the way up is
// open unless it's the top.
void FileBrowser::setRoot (const File& newRootDirectory)
{
    const bool another = shownFolder != newRootDirectory;
    if (another)
    {
        rowList.setVerticalPosition (0);
        const auto path = pathShown (newRootDirectory);
        std::vector<String> rootNames, rootPaths;
        getRoots (rootNames, rootPaths);
        const auto same = [&] (const String& p) { return p.equalsIgnoreCase (path); };
        bool known = std::any_of (rootPaths.begin(), rootPaths.end(), same);
        for (int i = pathChoice.getNumItems(); ! known && --i >= 0;) known = same (pathChoice.getItemText (i));
        if (! known) pathChoice.addItem (path, pathChoice.getNumItems() + 2);
    }
    shownFolder = newRootDirectory;
    if (another) readFolder();

    pathChoice.setText (pathShown (shownFolder), ComboBox::Notify::none);
    const auto up = shownFolder.getParentDirectory();
    upButtonView->setEnabled (up.isDirectory() && up != shownFolder);
    if (another && rootChanged) rootChanged (shownFolder);
}

void FileBrowser::setFileName (const String& newName)
{
    nameField.setText (newName, true);
    chooseInList (shownFolder.getChildFile (newName));
}

// The path box's places: the system's (separators where it says), then a separator
// before the folders been to.
void FileBrowser::fillPathChoice()
{
    pathChoice.clear (ComboBox::Notify::none);
    std::vector<String> rootNames, rootPaths;
    getRoots (rootNames, rootPaths);
    for (int i = 0; i < (int) rootNames.size(); ++i)
    {
        if (rootNames[(size_t) i].isEmpty()) pathChoice.addSeparator();
        else pathChoice.addItem (rootNames[(size_t) i], i + 1);
    }
    pathChoice.addSeparator();
}

void FileBrowser::goUp() { setRoot (getRoot().getParentDirectory()); }

void FileBrowser::refresh() { readFolder(); }

String FileBrowser::getActionVerb() const
{
    return isSaveMode() ? ((flags & canSelectDirectories) != 0 ? String ("Choose") : String ("Save")) : String ("Open");
}

FileBrowser::Roots& FileBrowser::rootsForTests() { static Roots r; return r; }

// The places the path box offers: on Windows each drive (with its label, or what kind it
// is) and the user's folders; on the Mac the user's folders and the disks; on Linux the
// top, home and the desktop. An empty name and path make a separator.
void FileBrowser::getRoots (std::vector<String>& names, std::vector<String>& paths)
{
    if (auto& test = rootsForTests()) { test (names, paths); return; }
    const auto addRoot = [&] (const String& path, const String& name)
    {
        paths.push_back (path);
        names.push_back (name);
    };
    const auto addFolder = [&] (File::SpecialLocationType where, const String& name)
    {
        addRoot (File::getSpecialLocation (where).getFullPathName(), name);
    };
   #if KF_WINDOWS
    // Each drive: a disk with its label ("Hard Drive" when it has none), a CD or DVD drive as one.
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
        const auto path = name;
        // The drive's root with its backslash (D:\ not D:): Windows' calls want it; asked
        // "D:", the label came back only for the drive Kalibre was on (Build 901).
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
        addRoot (path, name);
    }
    addRoot ({}, {});
    addFolder (File::userDocumentsDirectory, "Documents");
    addFolder (File::userMusicDirectory, "Music");
    addFolder (File::userPicturesDirectory, "Pictures");
    addFolder (File::userDesktopDirectory, "Desktop");
   #elif KF_MAC
    addFolder (File::userHomeDirectory, "Home folder");
    addFolder (File::userDocumentsDirectory, "Documents");
    addFolder (File::userMusicDirectory, "Music");
    addFolder (File::userPicturesDirectory, "Pictures");
    addFolder (File::userDesktopDirectory, "Desktop");
    addRoot ({}, {});
    for (auto& volume : File ("/Volumes").findChildFiles (File::findDirectories, false))
        if (volume.isDirectory() && ! volume.getFileName().startsWithChar ('.')) addRoot (volume.getFullPathName(), volume.getFileName());
   #else
    addRoot ("/", "/");
    addFolder (File::userHomeDirectory, "Home folder");
    addFolder (File::userDesktopDirectory, "Desktop");
   #endif
}

// 20 in at the sides and 5 at the top and bottom: the path box along the top (50 left for
// the up button, 6 from it), the name box along the bottom (20 in, its label to its left),
// the list between them, 10 from each.
void FileBrowser::resized()
{
    const int sectionHeight = 22, buttonWidth = 50;
    auto b = localBounds().reduced (20, 5);
    auto top = b.withHeight ((float) sectionHeight);
    b = b.withTrimmedTop ((float) sectionHeight);
    auto bottom = b.withTrimmedTop (b.h - (float) sectionHeight);
    b = b.withHeight (b.h - (float) sectionHeight);
    pathChoice.setBounds (top.withWidth (top.w - (float) buttonWidth));
    top = top.withTrimmedLeft (top.w - (float) buttonWidth);
    top = top.withTrimmedLeft (6);
    upButtonView->setBounds (top);
    bottom = bottom.withTrimmedLeft (20);
    nameField.setBounds (bottom);
    rowList.setBounds (b.reduced (0, 10));
    placeLabel();
}

void FileBrowser::placeLabel()
{
    nameLabel.setFont (draw::ofHeight (15.0f));
    const auto font = nameLabel.getFont();
    const auto border = nameLabel.getBorderSize();
    const auto box = nameField.bounds();
    const int width = std::min ((int) std::lround (draw::measurer().layOut (nameLabel.getText(), font).width + 0.5f) + border.left + border.right,
                                (int) box.x);
    nameLabel.setBounds ({ box.x - (float) width, box.y, (float) width, box.h });
}

// Ctrl+H on Windows and Linux: hidden files shown or not.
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

void FileBrowser::tellChosen()
{
    if (selectionChanged) selectionChanged();
}

// The rows chosen that can be: they're what's chosen (if any are), their names in the
// name box, a comma between.
void FileBrowser::rowsChosen()
{
    std::vector<File> suitable;
    for (int i = 0; i < rowList.getNumSelectedRows(); ++i)
        if (const auto f = fileAt (rowList.getSelectedRow (i)); canChoose (f)) suitable.push_back (f);
    if (! suitable.empty())
    {
        picked = suitable;
        String names;
        for (size_t i = 0; i < suitable.size(); ++i) names += (i > 0 ? ", " : "") + suitable[i].getRelativePathFrom (getRoot());
        nameField.setText (names, false);
    }
    tellChosen();
}

// A folder gone into (its name cleared, when choosing folders, unless asked not to); a
// file told.
void FileBrowser::doubleClicked (const File& f)
{
    if (f.isDirectory())
    {
        setRoot (f);
        if ((flags & canSelectDirectories) != 0 && (flags & doNotClearFileNameOnRootChange) == 0) nameField.setText ({});
    }
    else if (fileDoubleClicked)
        fileDoubleClicked (f);
}

// Return in the name box: a path typed goes there (a folder shown, or a file's folder
// shown and the file chosen); a name alone is as a double-click on it.
void FileBrowser::nameReturned()
{
    const auto text = nameField.getText();
    if (text.containsChar (File::getSeparatorChar()))
    {
        const auto f = shownFolder.getChildFile (text);
        if (f.isDirectory())
        {
            setRoot (f);
            picked.clear();
            if ((flags & doNotClearFileNameOnRootChange) == 0) nameField.setText ({});
        }
        else
        {
            setRoot (f.getParentDirectory());
            picked.clear();
            picked.push_back (f);
            nameField.setText (f.getFileName());
        }
    }
    else
        doubleClicked (getSelectedFile (0));
}

// A place chosen in the path box, or a path typed there: the nearest folder that's there.
void FileBrowser::pathChosen()
{
    const auto newText = pathChoice.getText().trim().unquoted();
    if (newText.isEmpty()) return;
    const auto index = pathChoice.getSelectedId() - 1;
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
    // Looked at every 2 seconds: read again when Kalibre comes back to the front.
    const auto& sys = DrawnMenu::system();
    const bool inFront = sys.inFront ? sys.inFront() : true;
    if (wasInFront != inFront)
    {
        wasInFront = inFront;
        if (inFront) refresh();
    }
}

// ---- the list ----

// A file chosen in the list; one not listed yet waits, chosen once it's read.
void FileBrowser::chooseInList (const File& f)
{
    lastFolder = shownFolder;
    for (int i = (int) files.size(); --i >= 0;)
        if (fileAt (i) == f)
        {
            toChoose = File();
            rowList.updateContent();
            rowList.selectRow (i);
            return;
        }
    rowList.deselectAllRows();
    toChoose = f;
}

// Read: the list shown again, the choice let go in another folder, a waiting file chosen.
void FileBrowser::afterRead()
{
    rowList.updateContent();
    if (lastFolder != shownFolder)
    {
        toChoose = File();
        lastFolder = shownFolder;
        rowList.deselectAllRows();
    }
    if (toChoose != File()) chooseInList (toChoose);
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

void FileBrowser::selectedRowsChanged (int) { rowsChosen(); }

void FileBrowser::returnKeyPressed (int row) { doubleClicked (fileAt (row)); }

// ---- FileChooserBox: the panel around it ----

FileChooserBox::FileChooserBox (const String& title, const String& desc, FileBrowser& browser, bool warn)
    : browserShown (browser), ok (browser.getActionVerb()), cancel ("Cancel"), newFolder ("New Folder"),
      titleText (title), instructions (desc), warnAboutOverwriting (warn)
{
    describe (Role::dialog, title);
    add (browserShown);
    add (ok);
    add (cancel);
    add (newFolder);
    newFolder.setVisible (false);
    ok.onClick = [this] { okPressed(); };
    cancel.onClick = [this] { cancelPressed(); };
    newFolder.onClick = [this] { createNewFolder(); };
    std::weak_ptr<bool> here = alive;
    browserShown.selectionChanged = [this, here] { if (! here.expired()) selectionChanged(); };
    browserShown.fileDoubleClicked = [this, here] (const File&)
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
    browserShown.selectionChanged = nullptr;
    browserShown.fileDoubleClicked = nullptr;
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
    browserShown.setBounds (area.withHeight (area.h - (float) buttonHeight - 20.0f));
    area = area.withTrimmedTop (area.h - (float) buttonHeight - 20.0f);
    auto buttonArea = area.reduced (16, 10);
    auto fit = [&] (Button& b)
    {
        return (float) (int) (l != nullptr ? l->buttonWidth (b, (float) buttonHeight) : (float) buttonHeight + 8.0f * (float) b.getButtonText().length());
    };
    const float okWidth = fit (ok);
    // From the right: Open or Save, 16 wider than its words need; 16 apart, Cancel; New
    // Folder at the left.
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
    // Return (alone) for Open or Save, Escape for Cancel.
    if (key.code() == Key::enter && ! key.modifiers().isAnyKeyDown()) { ok.triggerClick(); return true; }
    if (key.code() == Key::escape) { cancel.triggerClick(); return true; }
    return false;
}

void FileChooserBox::selectionChanged()
{
    ok.setEnabled (browserShown.currentFileIsValid());
    newFolder.setVisible (browserShown.isSaveMode() && browserShown.getRoot().isDirectory());
}

void FileChooserBox::okPressed()
{
    if (warnAboutOverwriting && browserShown.isSaveMode() && browserShown.getSelectedFile (0).exists() && ask)
    {
        Asked q;
        q.title = "File already exists";
        q.message = "There's already a file called: " + browserShown.getSelectedFile (0).getFullPathName()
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
    if (! browserShown.getRoot().isDirectory() || ! ask) return;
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
    const auto parent = browserShown.getRoot();
    if (! parent.getChildFile (name).createDirectory().wasOk() && ask)
    {
        Asked q;
        q.title = "New Folder";
        q.message = "Couldn't create the folder!";
        ask (q, [] (bool, const String&) {});
    }
    browserShown.refresh();
}

} // namespace kf::ui
