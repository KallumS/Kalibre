/*
    LibraryView - the browser's Sounds tab (decision 0094): the samples and
    MIDI files in the folders the musician chose, to hear, mark as
    favourites and bring into the song.

        ┌───────────────────────────────┐
        │ Folders | All Items | ★ Only  │  how the list is shown
        │ A to Z ▾ | Sync | Folders…    │  its order; previews at the song's tempo
        │ scanning, or how many         │
        │ ┌───────────────────────────┐ │
        │ │ name, length, tempo       │ │  the chosen one: its waveform,
        │ │ ▁▃▇▅▃▂▁ (or its notes)    │ │  or its notes, and the playhead
        │ └───────────────────────────┘ │
        │ ▾ Samples              412    │  folders open and shut
        │   ☆ Kick 01      ▁▇▃▁         │  click to hear it; ☆ to keep it
        └───────────────────────────────┘

    Click a sound to hear it, then Up and Down to hear the next; Left and
    Right shut and open folders; Return puts it on the chosen track at the
    cursor. Drag it onto a track, or right-click it for a new track with
    Kalibre Sampler or Kalibre Synth.
*/

#pragma once

#include "Controller.h"
#include "LibraryScanner.h"
#include "PreviewPlayer.h"
#include "Theme.h"
#include "Declared.h"
#include "Uikf.h"

namespace kal
{


// A panel that says what it shows (kf::ui::Declared, 0209).
class LibraryView : public kf::ui::Declared, private kf::Timer
{
public:
    kf::String nothingSaid() const;   // over an empty list: why it is
    explicit LibraryView (Controller&);
    ~LibraryView() override;

    void setFilter (const kf::String&);
    // Where the settings and the index live: Kalibre's own folder, or another (tests).
    static kf::File defaultStore();
    void useStore (const kf::File&);

    library::Settings& settings() { return s; }
    void saveSettings();
    void settingsChanged();                      // the folders changed: save, list again, scan
    void rescan();
    LibraryScanner& scanner() { return *scan; }
    PreviewPlayer& player() { return *preview; }

    // Asks for folders and adds them (a chooser, then `then`).
    void chooseFolders (std::function<void()> then = {});
    // Once the folders are looked through, the message line says what was found (0133).
    void sayWhatWasFound();
    // The first time Kalibre opens: which folders to look in (asked once).
    void askOnFirstRun (std::function<void()> chose);
    std::function<void()> onEditFolders;         // opens the Library Folders window

    // What's shown, and doing what a click or a key does (also for tests).
    const std::vector<library::Row>& shown() const { return rows; }
    theme::ListBox& list() { return listBox; }
    theme::HouseButton& autoPlayToggle() { return *findAs<theme::HouseButton> ("auto-play"); }
    void refreshRows();
    // Chooses the row's sound and, with Auto-Play on (or `play`), plays it.
    void hear (int row, bool play = false);
    void hear (const std::string& path, bool play = false);   // one that may be in a shut folder: the map's (0213)
    void playChosen();                           // the chosen sound, or stop it if it's playing
    void toggleOpen (int row);
    void toggleFavourite (const std::string& path);
    enum class NewTrack { Sampler, Synth, Clip };
    bool newTrackFrom (const std::string& path, NewTrack);
    bool putAtCursor (const std::string& path);
    const library::Item* item (const std::string& path) const;
    drumsound::Verdict drumOf (const library::Item& it) { return drumCache.of (it); }
    std::string chosenPath() const;
    // For the map (0213): what a right-click offers, what's written under a name, and its waveform
    // (or notes), no more finely than `r` can show; and told when what's listed has changed.
    void itemMenu (const std::string& path);
    kf::String detailsOf (const library::Item&);
    static void drawItem (Pen&, const library::Item&, kf::draw::Rect r, kf::draw::Colour);
    std::vector<library::Row> everyRow();       // every sound the buttons let through, in one list, whatever's searched for
    std::function<void()> onRows;

private:
    Controller& c;
    kf::File store;
    library::Settings s;
    std::unique_ptr<LibraryScanner> scan;
    std::unique_ptr<PreviewPlayer> preview;
    std::vector<library::Row> rows;
    kf::String filter;
    kf::String lastStatus;

    drumsound::Cache drumCache;          // each sound's verdict, kept between filterings (0106)
    void drumsMenu();
    kf::ui::Part shows() override;
    uikf::FilePanels chooser;

    struct Strip;
    struct Model;
    struct List;
    std::unique_ptr<Strip> strip;
    std::unique_ptr<Model> model;
    std::unique_ptr<theme::ListBox> listPtr;
    theme::ListBox& listBox;

    double songBpm() const;
    void orderMenu();
    void folderMenu (int row);
    void timerCallback() override;
    kf::String status() const;
    std::unique_ptr<theme::ListBox> makeList();
    kf::String shownFor;   // what was looked for when the rows were last found
    friend struct Model;
    friend struct List;
};

} // namespace kal
