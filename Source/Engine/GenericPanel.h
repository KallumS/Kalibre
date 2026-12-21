/*
    GenericPanel - a device with no window of its own: a list of its controls
    (0199 layer 7, piece 5c, step 5, part 4d).

    A row for each parameter that can be automated, 40 high: its name on the
    left, its unit on the right, and between them a control chosen by what it
    is: a tick box for on or off, two buttons for two steps, a menu for steps
    with words (fewer than 1000), else a slider and its value. A plug-in's
    groups are headings in a tree. A value is followed as it changes (looked
    at every 20 ms after a change, up to a quarter second between looks while
    nothing does) and set with a gesture around it. Drawn with Kalibre's own
    tree and controls (0199 layer 7, piece 6, step 4b).
    Tests/App/TestGenericPanel.cpp holds it to the kept answers.
*/

#pragma once

#include "DevicePanel.h"

#include <memory>

namespace kal::editors
{

class GenericPanel final : public DevicePanel
{
public:
    explicit GenericPanel (DeviceInstance&);
    ~GenericPanel() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;

private:
    struct Pimpl;
    std::unique_ptr<Pimpl> pimpl;
};

} // namespace kal::editors
