// The host's run loop on Linux (VST3's Linux::IRunLoop): a host that gives one through its
// context or a view's frame has the plug-in's jobs for later run on the host's thread, the
// plug-in's own thread stopped meanwhile; without one the jobs stay on the plug-in's thread
// (Later.cpp). Found by CI's Build 894 (0199 layer 7, piece 4): the test VST3 called its
// host from a thread of its own, where a plug-in is expected on the host's, and Kalibre's
// tests crashed. Elsewhere nothing: the Mac's main queue and Windows' window are the
// host's already.
#pragma once

#include "Core.h"

#include <pluginterfaces/gui/iplugview.h>

#include <cstring>
#include <set>

namespace kaltest
{
#if ! defined (__APPLE__) && ! defined (_WIN32)
// The plug-in's one handler for the host's loops: attached to the first of those it's given.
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

    // A loop given: the thread giving it is the message thread from now.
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

// While it lives, the run loop (if any) the host gives through what it's asked of, held.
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
