#include "Locks.h"
#include "MidiFile.h"
#include "Clock.h"
#include "Maths.h"
#include "LibraryScanner.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include "AudioFiles.h"
#include "OwnTypes.h"
#include "AudioTools.h"
#include "Loudness.h"

namespace kal
{

double audioFileTempo (const kf::String& fileName, const kf::audio::Metadata& metadata)
{
    if (const double named = library::tempoFromName (kf::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension().toStdString()); named > 0)
        return named;
    // As JUCE's StringPairArray::getValue: the value, or the default when there's no such key.
    auto value = [&metadata] (const char* key) { auto it = metadata.find (key); return it != metadata.end() ? it->second : kf::String ("0"); };
    if (value (kf::audio::tags::acidOneShot).getIntValue() != 0) return 0;
    const double acid = value (kf::audio::tags::acidTempo).getDoubleValue();
    return acid >= 40 && acid <= 300 ? acid : 0;
}

LibraryScanner::LibraryScanner (kf::File f, std::int64_t openLaterOver) : Thread ("Kalibre library scan"), indexFile (std::move (f))
{
    // A big index (tens of thousands of sounds) is opened on the scan's thread when
    // it starts, so Kalibre isn't held up opening; a small one at once.
    if (indexFile.existsAsFile())
    {
        if (indexFile.getSize() > openLaterOver) pendingOpen = true;
        else
        {
            std::ifstream in (indexFile.getFullPathName().toStdString(), std::ios::binary);
            library::readIndex (in, live);
        }
    }
}

// Written beside it and then put in its place, so a save cut short (Kalibre quit,
// the Mac turned off) leaves the last one whole.
bool LibraryScanner::saveIndex (const library::Index& index, const kf::File& to)
{
    to.getParentDirectory().createDirectory();
    const auto part = to.getSiblingFile (to.getFileName() + ".part");
    {
        std::ofstream out (part.getFullPathName().toStdString(), std::ios::binary | std::ios::trunc);
        if (! out || ! library::writeIndex (index, out)) return false;
    }
    return part.moveFileTo (to);
}

LibraryScanner::~LibraryScanner()
{
    // Time for the scan to save what it has read since its last save (a few
    // seconds with half a million sounds); cut off, the last save stays whole.
    stopThread (15000);
    cancelPendingUpdate();
}

kf::String LibraryScanner::wildcard()
{
    return audiofile::wildcardForAll() + ";*.mid;*.midi";
}

void LibraryScanner::scan (const std::vector<std::string>& toScan)
{
    {
        // Still opening the index: it scans these folders once it's open.
        const kf::ScopedLock sl (lock);
        if (pendingOpen && isThreadRunning()) { folders = toScan; return; }
    }
    stopThread (4000);
    folders = toScan;
    found = 0;
    read = 0;
    analysed = 0;
    toRead = 0;
    startThread (Thread::Priority::low);
}

// What the scan hears in a sample (0095): its loudness (BS.1770, as the
// master's meter), its loudest sample, its note, and, when its name and file
// don't say, its tempo. The first minute is enough.
void LibraryScanner::listen (kf::audio::Reader& r, library::Item& it)
{
    const int n = (int) kf::smallest<std::int64_t> (r.lengthInSamples, (std::int64_t) (r.sampleRate * 60.0));
    kf::audio::Buffer<float> buf (kf::largest (1, kf::smallest (2, (int) r.numChannels)), n);
    if (! audiofile::read (r, buf, 0, n, 0, true, buf.getNumChannels() > 1)) return;
    if (buf.getNumChannels() == 2 && r.numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, n);

    const float top = buf.getMagnitude (0, n);
    it.peakDb = top > 0 ? 20.0 * std::log10 ((double) top) : library::silentDb;
    loudness::Meter meter;
    meter.prepare (r.sampleRate);
    const float* left = buf.getReadPointer (0);
    const float* right = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
    for (int at = 0; at < n; at += 4096) meter.process (left + at, right + at, kf::smallest (4096, n - at));
    // A mono file was measured on both sides: counted once, as BS.1770 counts its one channel.
    const double lufs = meter.integrated() - (r.numChannels == 1 ? 3.0103 : 0.0);
    it.lufs = lufs > -70 ? lufs : library::silentDb;

    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i) mono[(size_t) i] = buf.getNumChannels() > 1 ? 0.5f * (left[i] + right[i]) : left[i];
    it.note = audiotools::noteOf (mono.data(), n, r.sampleRate, &it.cents);
    const auto shape = audiotools::hitShape (mono.data(), n, r.sampleRate);   // 0106
    it.onsetMs = shape.onsetMs;
    it.attackMs = shape.attackMs;
    it.tailDb = shape.tailDb;
    it.zcr = shape.zcr;
    if (it.bpm <= 0)
    {
        const auto g = audiotools::tempoOf (mono.data(), n, r.sampleRate);
        if (g.bpm > 0) { it.bpm = g.bpm; it.bpmFrom = library::Item::TempoFrom::Heard; it.loop = g.loop; }
    }
}

// A sound read by the last version of the scan (0095): only its hit's shape (0106)
// added, from as much as a drum could be (8.5 seconds), not all of it heard again.
bool LibraryScanner::topUp (const kf::File& f, library::Item& it)
{
    auto r = audiofile::open (f);
    if (! r || r->sampleRate <= 0 || r->lengthInSamples <= 0) return false;
    const int n = (int) kf::smallest<std::int64_t> (r->lengthInSamples, (std::int64_t) (r->sampleRate * 8.5));
    kf::audio::Buffer<float> buf (kf::largest (1, kf::smallest (2, (int) r->numChannels)), n);
    if (! audiofile::read (*r, buf, 0, n, 0, true, buf.getNumChannels() > 1)) return false;
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
        mono[(size_t) i] = buf.getNumChannels() > 1 && r->numChannels > 1 ? 0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) : buf.getSample (0, i);
    const auto shape = audiotools::hitShape (mono.data(), n, r->sampleRate);
    it.onsetMs = shape.onsetMs;
    it.attackMs = shape.attackMs;
    it.tailDb = shape.tailDb;
    it.zcr = shape.zcr;
    it.analysis = library::analysisVersion;
    return true;
}

bool LibraryScanner::analyse (const kf::File& f, library::Item& it)
{
    it.path = f.getFullPathName().toStdString();
    it.size = f.getSize();
    it.modified = f.getLastModificationTime();
    it.readable = false;
    if (library::isMidiExtension (library::extensionOf (it.path)))
    {
        it.kind = library::Kind::Midi;
        kf::FileInputStream in (f);
        kf::midi::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) return false;
        const double tpq = mf.getTimeFormat() > 0 ? mf.getTimeFormat() : 960.0;
        it.notes.clear();
        it.beats = 0;
        it.bpm = 0;
        for (int t = 0; t < mf.getNumTracks(); ++t)
        {
            auto seq = *mf.getTrack (t);
            seq.updateMatchedPairs();
            for (int e = 0; e < seq.getNumEvents(); ++e)
            {
                const auto& m = seq.getEventPointer (e)->message;
                if (m.isTempoMetaEvent() && it.bpm <= 0) it.bpm = 60.0 / m.getTempoSecondsPerQuarterNote();
                if (! m.isNoteOn()) continue;
                const double start = m.getTimeStamp() / tpq;
                const int off = seq.getIndexOfMatchingKeyUp (e);
                const double end = off >= 0 ? seq.getEventPointer (off)->message.getTimeStamp() / tpq : start + 1;
                it.beats = kf::largest (it.beats, end);
                if (it.notes.size() < 4000) it.notes.push_back ({ (float) start, (float) kf::largest (0.01, end - start), m.getNoteNumber() });
            }
        }
        if (it.bpm < 20 || it.bpm > 400) it.bpm = 0;
        it.readable = ! it.notes.empty();
        return it.readable;
    }

    it.kind = library::Kind::Audio;
    auto r = audiofile::open (f);
    if (! r || r->sampleRate <= 0 || r->lengthInSamples <= 0) return false;
    it.sampleRate = r->sampleRate;
    it.channels = (int) r->numChannels;
    it.seconds = (double) r->lengthInSamples / r->sampleRate;
    it.bpm = audioFileTempo (f.getFileName(), r->metadata);
    // The waveform: the loudest of each of twice as many stretches as columns.
    // A long file is sampled a window at a time, so a whole album scans quickly.
    const int stretches = library::peakColumns * 2;
    const auto total = r->lengthInSamples;
    const bool sampled = it.seconds > 60.0;
    std::vector<float> loudest;
    loudest.reserve ((size_t) stretches);
    const int channels = kf::smallest (2, (int) r->numChannels);
    for (int i = 0; i < stretches; ++i)
    {
        const auto from = total * i / stretches;
        auto count = total * (i + 1) / stretches - from;
        if (sampled) count = kf::smallest<std::int64_t> (count, 4096);
        kf::audio::Reader::Levels levels[2];
        r->readMaxLevels (from, count, levels, channels);
        float m = 0;
        for (int c = 0; c < channels; ++c) m = kf::largest (m, std::abs (levels[c].lowest), std::abs (levels[c].highest));
        loudest.push_back (m);
    }
    it.peaks = library::peaksFrom (loudest);
    it.bpmFrom = it.bpm > 0 ? (library::tempoFromName (f.getFileNameWithoutExtension().toStdString()) > 0 ? library::Item::TempoFrom::Name
                                                                                                       : library::Item::TempoFrom::File)
                            : library::Item::TempoFrom::Unknown;
    listen (*r, it);
    it.analysis = library::analysisVersion;
    it.readable = true;
    return true;
}

void LibraryScanner::run()
{
    library::Index work;
    if (pendingOpen)
    {
        opening = true;
        {
            std::ifstream in (indexFile.getFullPathName().toStdString(), std::ios::binary);
            library::readIndex (in, work);
        }
        {
            const kf::ScopedLock sl (lock);
            shared = work;
            fresh = true;
            pendingOpen = false;
        }
        opening = false;
        triggerAsyncUpdate();
    }
    else
    {
        const kf::ScopedLock sl (lock);
        work = live;   // live isn't changed off the message thread while this runs: it's only replaced here, from `shared`
    }
    work.items.insert (away.items.begin(), away.items.end());   // known from before: only checked, if its drive is back
    std::vector<std::string> folders;
    {
        const kf::ScopedLock sl (lock);
        folders = this->folders;
    }
    const auto pattern = wildcard();

    // Every readable file under the folders, with its size and date.
    std::map<std::string, std::pair<std::int64_t, std::int64_t>> files;
    std::vector<std::string> gone;   // the chosen folders that aren't there now, each ending with a separator
    const auto under = [] (const kf::File& dir) { const auto path = dir.getFullPathName(); return (path.endsWith (kf::File::getSeparatorString()) ? path : path + kf::File::getSeparatorString()).toStdString(); };
    const auto isGone = [&gone] (const std::string& path) { return std::any_of (gone.begin(), gone.end(), [&path] (const std::string& f) { return path.compare (0, f.size(), f) == 0; }); };
    for (auto& folder : folders)
    {
        const kf::File dir (folder);   // JUCE's walk, with its guard against links that loop
        if (! dir.isDirectory()) { gone.push_back (under (dir)); continue; }
        bool stopped = false;
        dir.findChildFiles (kf::File::findFiles, true, pattern, kf::File::FollowSymlinks::noCycles, [&] (const kf::File::Found& e)
        {
            if (threadShouldExit()) { stopped = true; return false; }
            // Hidden: by the system, or (as on the Mac and Linux) named with a dot first, as Windows
            // doesn't hide those (a Mac's "._" files copied to a Windows drive).
            const auto rel = e.file.getRelativePathFrom (dir);
            if (e.isHidden || rel.startsWithChar ('.') || rel.contains ("/.") || rel.contains ("\\.")) return true;
            files[e.file.getFullPathName().toStdString()] = { e.size, e.modified };   // dates in whole seconds off Windows, as JUCE's listing gave them
            found = (int) files.size();
            return true;
        });
        if (stopped) return;
        if (! dir.isDirectory()) gone.push_back (under (dir));   // its drive went while it was looked through
    }
    for (auto it = files.begin(); it != files.end();) it = isGone (it->first) ? files.erase (it) : std::next (it);

    // What's gone, or no longer in a chosen folder, is forgotten; but what's in a chosen folder that
    // isn't there (a card or drive not connected) is only away: not shown, kept in the index, and only
    // checked when it's back, as reading a whole drive again is long, and hard on a card.
    away.items.clear();
    for (auto it = work.items.begin(); it != work.items.end();)
    {
        if (files.count (it->first) != 0) { ++it; continue; }
        if (isGone (it->first)) away.items.insert (*it);
        it = work.items.erase (it);
    }

    auto handOver = [this, &work]
    {
        const kf::ScopedLock sl (lock);
        shared = work;
        fresh = true;
        triggerAsyncUpdate();
    };
    auto save = [this, &work]
    {
        if (away.items.empty()) { saveIndex (work, indexFile); return; }
        auto all = work;
        all.items.insert (away.items.begin(), away.items.end());
        saveIndex (all, indexFile);
    };
    // Only what's new or changed is read; the rest was only checked.
    std::vector<std::pair<std::string, std::pair<std::int64_t, std::int64_t>>> pending;
    for (auto& [path, info] : files)
    {
        const auto cached = work.items.find (path);
        if (library::needsScan (cached != work.items.end() ? &cached->second : nullptr, info.first, info.second)) pending.push_back ({ path, info });
    }
    toRead = (int) pending.size();
    handOver();
    // A big library is handed to the list less often: each hand-over copies it.
    const std::uint32_t handOverEvery = work.items.size() + pending.size() > 20000 ? 15000u : 400u;
    auto lastHandOver = kf::time::msCounter();
    int n = 0, sinceSave = 0;
    for (auto& [path, info] : pending)
    {
        if (threadShouldExit()) break;
        library::Item item;
        const auto cached = work.items.find (path);
        const bool onlyShape = cached != work.items.end() && cached->second.size == info.first && cached->second.modified == info.second
                            && cached->second.kind == library::Kind::Audio && cached->second.analysis == 2;
        if (onlyShape) { item = cached->second; if (! topUp (kf::File (path), item)) item.analysis = library::analysisVersion; }
        else analyse (kf::File (path), item);
        // Gone meanwhile (its drive pulled out): not taken for a sound that can't be read, but read next time.
        if (! kf::File (path).existsAsFile()) continue;
        ++analysed;
        item.size = info.first;
        item.modified = info.second;
        work.items[path] = std::move (item);
        read = ++n;
        if (++sinceSave >= kf::largest (1, saveEvery)) { save(); sinceSave = 0; }
        const auto now = kf::time::msCounter();
        if (now - lastHandOver > handOverEvery) { handOver(); lastHandOver = now; }
        if (afterEach) afterEach();
    }
    handOver();
    save();
}

void LibraryScanner::handleAsyncUpdate()
{
    {
        const kf::ScopedLock sl (lock);
        if (! fresh) return;
        live = std::move (shared);
        shared = {};
        fresh = false;
    }
    if (onChange) onChange();
}

bool LibraryScanner::waitUntilDone (int ms)
{
    const auto until = kf::time::msCounter() + (std::uint32_t) ms;
    while (isThreadRunning() && kf::time::msCounter() < until)
        kf::messages::runDispatchLoopUntil (20);
    handleUpdateNowIfNeeded();
    return ! isThreadRunning();
}

} // namespace kal
