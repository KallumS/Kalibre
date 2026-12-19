// The host's run loop on Linux, as JUCE's VST3 wrapper takes it (its EventHandler and
// ScopedRunLoop, juce_audio_plugin_client_VST3.cpp): a host that gives Linux::IRunLoop
// through its context (JUCE's hosting does) or a view's frame has the plug-in's jobs for
// later run on its own thread, the plug-in's own thread stopped meanwhile. Without one the
// jobs stay on the plug-in's thread (Later.cpp), as JUCE's detail::MessageThread. Found by
// CI's Build 894 (0199 layer 7, piece 4): the own test VST3 called JUCE's hosting from a
// thread of its own, where JUCE's made one is on the host's, and Kalibre's tests crashed.
// Elsewhere nothing: the Mac's main queue and Windows' window are the host's already.
#pragma once

#include "Core.h"

#include <pluginterfaces/gui/iplugview.h>

#include <cstring>
#include <set>

namespace kaltest
{
#if ! defined (__APPLE__) && ! defined (_WIN32)
// JUCE's EventHandler: one for the plug-in, its loops' first one the one it's attached to.
class LoopHandler final : public Steinberg::Linux::IEventHandler
{
public:
    Steinberg::tresult PLUGIN_API queryInterface (const Steinberg::TUID iid, void** obj) override
    {
        if (std::memcmp (iid, Steinberg::FUnknown::iid, sizeof (Steinberg::TUID)) == 0
            || std::memcmp (iid, Steinberg::Linux::IEventHandler::iid, sizeof (Steinberg::TUID)) == 0)
        { *obj = static_cast<Steinberg::Linux::IEventHandler*> (this); return Steinberg::kResultOk; }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }    // never ended, as Later.cpp's loop
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    void PLUGIN_API onFDIsSet (Steinberg::Linux::FileDescriptor) override { runLaterJobs(); }

    // As JUCE's registerHandlerForRunLoop: the thread giving one is the message thread from now.
    void add (Steinberg::Linux::IRunLoop* l)
    {
        if (l == nullptr) return;
        refresh ([&] { loops.insert (l); });
        hostLoopAttached (true);
    }
    void remove (Steinberg::Linux::IRunLoop* l)
    {
        if (l == nullptr) return;
        refresh ([&] { if (auto i = loops.find (l); i != loops.end()) loops.erase (i); });
        if (attachedTo == nullptr) hostLoopAttached (false);
    }

private:
    template <typename Change>
    void refresh (Change change)
    {
        if (attachedTo != nullptr) attachedTo->unregisterEventHandler (this);
        attachedTo = nullptr;
        change();
        if (! loops.empty())
        {
            attachedTo = *loops.begin();
            attachedTo->registerEventHandler (this, laterFd());
        }
    }

    std::multiset<Steinberg::Linux::IRunLoop*> loops;
    Steinberg::Linux::IRunLoop* attachedTo = nullptr;
};

inline LoopHandler& loopHandler()
{
    static LoopHandler* h = new LoopHandler();
    return *h;
}

// JUCE's ScopedRunLoop: the run loop, if any, the host gives through what it's asked of.
struct HostLoopUse
{
    Steinberg::Linux::IRunLoop* loop = nullptr;
    explicit HostLoopUse (Steinberg::FUnknown* from)
    {
        void* p = nullptr;
        if (from != nullptr && from->queryInterface (Steinberg::Linux::IRunLoop::iid, &p) == Steinberg::kResultOk)
            loop = static_cast<Steinberg::Linux::IRunLoop*> (p);
        loopHandler().add (loop);
    }
    ~HostLoopUse()
    {
        loopHandler().remove (loop);
        if (loop != nullptr) loop->release();
    }
    HostLoopUse (const HostLoopUse&) = delete;
    HostLoopUse& operator= (const HostLoopUse&) = delete;
};
#else
struct HostLoopUse
{
    explicit HostLoopUse (Steinberg::FUnknown*) {}
};
#endif
} // namespace kaltest
