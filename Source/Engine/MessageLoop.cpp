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
};
} // namespace

void useJuceMessageLoop()
{
    static auto* loop = new JuceLoop();   // never deleted: a thread may post while the program ends
    kf::messages::setLoop (loop);
}
} // namespace kal
