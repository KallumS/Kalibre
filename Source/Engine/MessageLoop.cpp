#include "MessageLoop.h"

#include "Messages.h"

#include <juce_events/juce_events.h>

namespace kal
{
namespace
{
// One message of JUCE's for each of kf's, so everything posted, by either, runs in
// the order it was posted.
struct JuceLoop final : public kf::messages::Loop
{
    bool post (std::function<void()> f) override { return juce::MessageManager::callAsync (std::move (f)); }
    bool isMessageThread() override { return juce::MessageManager::existsAndIsCurrentThread(); }
    void runDispatchLoopUntil (int milliseconds) override
    {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating()) mm->runDispatchLoopUntil (milliseconds);
    }
    // One of JUCE's messages, made once and posted again as JUCE's AsyncUpdater
    // posts its own: nothing made each time (0199 layer 6).
    struct Message final : public juce::MessageManager::MessageBase
    {
        explicit Message (std::function<void()> f) : function (std::move (f)) {}
        std::function<void()> function;
        void messageCallback() override { function(); }
    };
    struct Prepared final : public kf::messages::Prepared
    {
        explicit Prepared (std::function<void()> f) : message (new Message (std::move (f))) {}
        juce::ReferenceCountedObjectPtr<Message> message;
        bool post() override { return message->post(); }
    };
    std::unique_ptr<kf::messages::Prepared> prepare (std::function<void()> f) override
    {
        return std::make_unique<Prepared> (std::move (f));
    }
   #if KF_LINUX || KF_BSD
    bool watch (int descriptor, std::function<void (int)> ready) override
    {
        juce::LinuxEventLoop::registerFdCallback (descriptor, std::move (ready));
        return true;
    }
    void unwatch (int descriptor) override { juce::LinuxEventLoop::unregisterFdCallback (descriptor); }
   #endif
};
} // namespace

void useJuceMessageLoop()
{
    static auto* loop = new JuceLoop();   // never deleted: a thread may post while the program ends
    kf::messages::setLoop (loop);
}

} // namespace kal
