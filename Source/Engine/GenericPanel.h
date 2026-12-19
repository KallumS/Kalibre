/*
    GenericPanel - a device with no window of its own: a list of its controls
    (0199 layer 7, piece 5c, step 5, part 4d).

    JUCE's GenericAudioProcessorEditor ported rule for rule onto the device's own
    parameters, in place of JUCE's editor drawn on JUCE's view of the device: a row
    for each automatable parameter, 40 high, its name on the left and its unit on
    the right; a plug-in's groups as headings in a tree, as JUCE's. Each row's
    control chosen as JUCE's chooses it: an on/off box for a boolean, two buttons
    for two steps, a menu for steps with words (fewer than 1000), else a slider and
    its value. Values read as JUCE's do (told of a change, then looked at at most
    every 20 ms; asleep up to a quarter second when nothing changes), set with a
    gesture around them. Drawn with Kalibre's own tree and controls (0199 layer 7, piece 6,
    step 4b). Proved against JUCE's in Tests/App/TestGenericPanel.cpp.
*/

#pragma once

#include "DevicePanel.h"

#include <memory>

namespace kal::editors
{

class GenericPanel final : public DevicePanel
{
public:
    // A view of Kalibre's own since 0199 layer 7, piece 6; its list Kalibre's own tree
    // (kf::ui::TreeView) and controls since step 4b.
    explicit GenericPanel (DeviceInstance&);
    ~GenericPanel() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;

private:
    struct Pimpl;
    std::unique_ptr<Pimpl> pimpl;
};

} // namespace kal::editors
