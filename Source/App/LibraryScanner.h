/*
    LibraryScanner - finds the samples and MIDI files in the chosen folders
    and learns what the browser shows about each (decision 0094).

    It runs on its own thread. Only files Kalibre can read are looked at
    (audio formats this Mac can decode, and MIDI), and a file already in the
    index is read again only if its size or date has changed, so after the
    first time a scan only checks. What it learns is handed to the message
    thread in batches (`onChange`), and the index is saved, a sound a line,
    every 50,000 sounds read and when it's done, so a first scan cut short by
    quitting carries on where it was. A drive that isn't connected keeps its
    place in the index, unseen, so it's only checked when it's back.
*/

#pragma once

#include "Messages.h"
#include "Threads.h"
#include "Locks.h"
#include "Library.h"
#include "AudioFormats.h"
#include "Files.h"


#include <functional>

namespace kal
{

// The tempo an audio file was made at: written in its name ("Drums 96bpm")
// or carried in it (a WAV's ACID chunk, unless it's a one-shot). 0 when unknown.
double audioFileTempo (const kf::String& fileName, const kf::audio::Metadata& metadata);

class LibraryScanner : private kf::Thread, private kf::AsyncUpdater
{
public:
    explicit LibraryScanner (kf::File indexFile, std::int64_t openLaterOver = bigIndex);
    ~LibraryScanner() override;

    // Message thread. The index as found so far.
    const library::Index& index() const { return live; }
    // Looks through these folders (and every folder inside), from the start.
    void scan (const std::vector<std::string>& folders);
    bool scanning() const { return isThreadRunning(); }
    int filesFound() const { return found.load(); }
    int filesRead() const { return read.load(); }
    int filesAnalysed() const { return analysed.load(); }   // read again this scan: new or changed
    int filesToRead() const { return toRead.load(); }       // new or changed, to be read this scan
    bool openingIndex() const { return opening.load() || pendingOpen.load(); }   // a big index being opened
    static constexpr std::int64_t bigIndex = 20 * 1024 * 1024;   // opened by the thread (tests choose another)
    // The index is saved after this many sounds are read (and when done or
    // stopped), so a scan cut short (Kalibre quit mid-way) carries on where it
    // was next time; each save of half a million sounds takes a few seconds.
    int saveEvery = 50000;
    static bool saveIndex (const library::Index&, const kf::File&);
    std::function<void()> afterEach;   // tests: called on the scan's thread after each sound read
    std::function<void()> onChange;

    // "*.wav;*.flac;...;*.mid;*.midi": every file this Mac's Kalibre can read.
    static kf::String wildcard();
    // What the browser shows about one file; false if it can't be read.
    static bool analyse (const kf::File&, library::Item&);
    static void listen (kf::audio::Reader&, library::Item&);
    static bool topUp (const kf::File&, library::Item&);

    // Tests: wait for the scan to finish, handing its results over.
    bool waitUntilDone (int milliseconds);

private:
    kf::File indexFile;
    library::Index live;                 // message thread
    library::Index away;                 // the scan's: sounds in chosen folders that aren't there now (a drive not connected)
    kf::CriticalSection lock;
    library::Index shared;               // the thread's latest, handed over
    bool fresh = false;
    std::vector<std::string> folders;    // set before the thread starts, or while it opens the index (under `lock`)
    std::atomic<bool> pendingOpen { false };   // the index is opened by the thread
    std::atomic<bool> opening { false };
    std::atomic<int> found { 0 }, read { 0 }, analysed { 0 }, toRead { 0 };

    void run() override;
    void handleAsyncUpdate() override;
};

} // namespace kal
