#include "Listening.h"
#include "Controller.h"

#include "AudioFiles.h"
#include "AudioTools.h"
#include "Chords.h"
#include "NoteMoving.h"
#include "PlayedChords.h"

#include <algorithm>
#include <cmath>

namespace kal
{

Listening::~Listening()
{
    alive.reset();
    pool.removeAllJobs (true, 10000);
}

std::shared_ptr<const harmony::HeardSound> Listening::to (const std::shared_ptr<const CachedAudio>& audio)
{
    if (! audio) return nullptr;
    // Audio nobody holds any more is forgotten, and its place in memory may be another's now.
    std::erase_if (kept, [] (const auto& k) { return k.second.of.expired(); });
    if (const auto it = kept.find (audio.get()); it != kept.end()) return it->second.sound;
    kept[audio.get()] = { audio, nullptr };
    pool.addJob ([this, audio, still = std::weak_ptr<bool> (alive)]
    {
        const auto& b = audio->buffer;
        std::vector<float> mono ((size_t) b.getNumSamples(), 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const auto* s = b.getReadPointer (ch);
            for (size_t i = 0; i < mono.size(); ++i) mono[i] += s[i];
        }
        auto heard = std::make_shared<const harmony::HeardSound> (harmony::hearNotes (mono.data(), (int) mono.size(), audio->sampleRate,
                                                                                      [] { return kf::ThreadPool::currentJobShouldExit(); }));
        kf::messages::post ([this, still, heard, what = std::weak_ptr<const CachedAudio> (audio)]
        {
            if (still.expired()) return;
            const auto now = what.lock();
            if (! now) return;
            if (const auto it = kept.find (now.get()); it != kept.end()) it->second.sound = heard;
            if (onDone) onDone();
        });
    });
    return nullptr;
}

//==============================================================================
harmony::HeardClips Controller::heardClips (bool detectedOnly, bool* waiting)
{
    harmony::HeardClips out;
    if (waiting) *waiting = false;
    for (Id id : harmony::audioToHear (project, detectedOnly))
    {
        const auto* c = project.clip (id);
        if (! c) continue;
        const auto& a = c->audio;
        // As it plays: its file, or its warped render, which starts where the clip's content does.
        const auto audio = engine.cache.forClip (*c, project.tempo, projectFolder());
        const auto sound = listening.to (audio);
        if (! sound)
        {
            // A file that isn't there is never ready: nothing to wait for.
            const auto path = kf::String (a.renderedFile.empty() ? a.file : a.renderedFile);
            const auto f = kf::File::isAbsolutePath (path) ? kf::File (path) : projectFolder().getChildFile (path);
            if (waiting && f.existsAsFile()) *waiting = true;
            continue;
        }
        const bool plain = a.warp == WarpMode::Off && ! a.reversed && std::abs (a.transpose) <= 1e-6;
        out[id] = { sound, plain ? a.sourceStart : 0.0 };
    }
    return out;
}

void Controller::findScale()
{
    bool waiting = false;
    const auto heard = heardClips (false, &waiting);
    findingScale = waiting;
    if (waiting)
    {
        say ("Finding the scale.", false, true);
        return;
    }
    const auto found = harmony::findScale (project, &heard);
    if (! found)
    {
        say ("No notes or audio to find a scale from.");
        return;
    }
    apply ("Find Scale", [found] (Project& p) { p.scale.root = found->root; p.scale.scale = found->scale; });
    say ("Scale set to " + kf::String (harmony::scaleName (project.scale)) + ".", false, true);
}

void Controller::heardMore()
{
    ++heardCount;
    if (findingScale) findScale();
    sendChangeMessage();
}

//==============================================================================
// A chord typed over the one there (0233).

std::set<Id> Controller::clipsOfChord (Tick start, Tick end) const
{
    std::set<Id> chosen, shown, notes;
    for (auto& t : project.tracks)
    {
        if (! t.holdsClips() || harmony::isDrumTrack (t)) continue;
        for (auto& cl : t.clips())
        {
            if (cl.muted || cl.end() <= start || cl.start >= end) continue;
            if (selectedClips.count (cl.id)) chosen.insert (cl.id);
            if (cl.detectChords) shown.insert (cl.id);
            if (cl.isMidi()) notes.insert (cl.id);
        }
    }
    return ! chosen.empty() ? chosen : ! shown.empty() ? shown : notes;
}

namespace
{
// The stretch of file a piece of a clip plays, its notes moved, in a file of its own; and the
// clip playing that. Half a second either side is kept as it was, for warping to look into, and
// a hundredth at each edge fades from one to the other, so it joins what's beside it.
bool moveNotesOf (Clip& clip, const std::array<int, 12>& by, const TempoMap& tempo, const kf::File& from, const kf::File& to)
{
    auto& a = clip.audio;
    kf::audio::Buffer<float> whole;
    double rate = 0;
    if (! Controller::readAudio (from, whole, rate)) return false;
    if (a.reversed) { whole.reverse (0, whole.getNumSamples()); a.reversed = false; }
    const Tick content = clip.start - clip.offset;
    const auto placeOf = [&] (Tick t)   // seconds into the file, at a tick of the content
    {
        const double s = audiotools::sourceSecondsAt (a, t);
        return s >= 0 || a.sourceBpm > 0 || a.markers.size() >= 2 ? s : a.sourceStart + tempo.secondsAt (content + t) - tempo.secondsAt (content);
    };
    // A looping piece plays its loop from anywhere in it.
    const Tick first = clip.loopLength > 0 ? 0 : clip.offset, last = clip.loopLength > 0 ? clip.loopLength : clip.offset + clip.length;
    const double s0 = placeOf (first), s1 = placeOf (last), length = whole.getNumSamples() / rate;
    const double start = std::clamp (s0 - 0.5, 0.0, length), end = std::clamp (s1 + 0.5, start, length);
    const int at = (int) (start * rate), count = (int) (end * rate) - at;
    if (count <= 0 || s1 <= s0) return false;
    kf::audio::Buffer<float> piece (whole.getNumChannels(), count), moved (whole.getNumChannels(), count);
    for (int ch = 0; ch < whole.getNumChannels(); ++ch)
        for (int i = 0; i < count; ++i) { piece.setSample (ch, i, whole.getSample (ch, at + i)); moved.setSample (ch, i, whole.getSample (ch, at + i)); }
    // The notes as they are in the file: before the clip's transposing, and a tape's speed.
    double up = a.transpose;
    if (a.warp == WarpMode::Repitch)
        if (const double seconds = tempo.secondsAt (content + last) - tempo.secondsAt (content + first); seconds > 0) up += 12 * std::log2 ((s1 - s0) / seconds);
    std::array<int, 12> inFile {};
    const int transposed = (int) std::lround (up);
    for (int pc = 0; pc < 12; ++pc) inFile[(size_t) pc] = by[(size_t) (((pc + transposed) % 12 + 12) % 12)];
    harmony::moveNotes (moved.getArrayOfWritePointers(), moved.getNumChannels(), count, rate, inFile);
    const double edge = 0.01 * rate, in = s0 * rate - at, out = s1 * rate - at;
    for (int ch = 0; ch < piece.getNumChannels(); ++ch)
        for (int i = 0; i < count; ++i)
        {
            const float w = (float) std::clamp (std::min (((double) i - in) / edge, (out - (double) i) / edge), 0.0, 1.0);
            piece.setSample (ch, i, piece.getSample (ch, i) * (1 - w) + moved.getSample (ch, i) * w);
        }
    auto writer = audiofile::floatWav (to, rate, piece.getNumChannels());
    if (! writer || ! audiofile::writeWhole (*writer, piece, 0, count))
    {
        if (writer) { writer.reset(); to.deleteFile(); }
        return false;
    }
    writer.reset();
    const double less = at / rate;
    a.file = to.getFullPathName().toStdString();
    a.renderedFile.clear();
    a.fileSampleRate = rate;
    a.fileChannels = piece.getNumChannels();
    a.sourceStart -= less;
    for (auto& m : a.markers) m.sourceSeconds -= less;
    clip.offlineFx = {};   // they're in it
    return true;
}
} // namespace

bool Controller::changeChord (Tick start, Tick end, const kf::String& from, const kf::String& to)
{
    const auto was = from.trim().toStdString(), now = to.trim().toStdString();
    if (! chords::parse (now).valid())
    {
        say (to.trim().quoted() + " isn't a chord Kalibre can read. Try Cm7, F#dim, Bbsus4 or C/E.", true);
        return false;
    }
    Project next = project;
    const auto done = playchords::change (next, clipsOfChord (start, end), { start, end }, was, now);
    int audio = done.transposed;
    for (auto& piece : done.audio)
    {
        auto* clip = next.clip (piece.clip);
        if (! clip) continue;
        const auto source = fileOf (*clip);
        const auto out = recordingsFolder().getNonexistentChildFile (source.getFileNameWithoutExtension() + " " + to.trim().replaceCharacter ('/', ' '), ".wav");
        if (! moveNotesOf (*clip, piece.by, next.tempo, source, out))
        {
            say ("The audio couldn't be changed. Check that its file is there and the disk has room.", true);
            return false;
        }
        ++audio;
    }
    if (done.midiNotes == 0 && audio == 0)
    {
        typeChord (start, end, to);
        say ("There are no notes there to change.");
        return false;
    }
    apply ("Change Chord to " + to.trim(), [&next] (Project& p) { p = std::move (next); });
    say (from.trim() + " changed to " + to.trim() + ".", false, true);
    return true;
}

} // namespace kal
