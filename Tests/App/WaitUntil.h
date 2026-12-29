// A click or a change is answered by a message, a moment later. On a busy computer that can
// be more than the few milliseconds a test gives it: this waits for the answer itself, up to
// 10 seconds, and returns at once when it's there. The test's own CHECK says if it never came.
#pragma once

#include "Messages.h"

namespace kal::testing
{
template <typename Done>
void waitUntil (Done&& done)
{
    for (int i = 0; i < 500 && ! done(); ++i) kf::messages::runDispatchLoopUntil (20);
}
} // namespace kal::testing
