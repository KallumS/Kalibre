/*
    Listening - the song's audio clips listened to for their notes (decision
    0232), one at a time on a thread of its own, so their chords can be in the
    chord lane and their key found. What's been heard is kept while its audio
    is, never saved: opening a song listens again, a second or so a clip.
*/

#pragma once

#include "Harmony.h"
#include "Threads.h"
#include "Warp.h"

#include <functional>
#include <map>
#include <memory>

namespace kal
{

class Listening
{
public:
    ~Listening();

    // What's heard in this audio, or nothing yet: then it's begun, and `onDone` is
    // called (message thread) when it has been.
    std::shared_ptr<const harmony::HeardSound> to (const std::shared_ptr<const CachedAudio>&);
    std::function<void()> onDone;

private:
    struct Kept
    {
        std::weak_ptr<const CachedAudio> of;
        std::shared_ptr<const harmony::HeardSound> sound;   // none while it's being listened to
    };
    std::map<const CachedAudio*, Kept> kept;   // the message thread's own
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    kf::ThreadPool pool { 1, "Listening", kf::Thread::Priority::low };
};

} // namespace kal
