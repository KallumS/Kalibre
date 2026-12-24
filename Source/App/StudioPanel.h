/*
    StudioPanel - the Studio window (File > Studio): how this Mac's other gear is
    connected (decisions 0034, 0035). MIDI clock and timecode out, a clock to
    follow, Ableton Link, a Mackie Control surface's ports, and OSC. Saved
    with the app, so every song uses the same studio.
*/

#pragma once

#include "OwnMidi.h"
#include "Controller.h"
#include "Declared.h"

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209): the studio's settings as they are,
// each control changing its own and nothing else.
class StudioPanel : public kf::ui::Declared, private kf::Timer
{
public:
    explicit StudioPanel (Controller&);
    void paint (kf::draw::Canvas&) override;
    int preferredHeight() const;
    int agentsTop() const;   // where AI Agents begins

private:
    Controller& c;
    std::vector<ownmidi::PortInfo> ins, outs;   // Kalibre's own port lists (0199 layer 7, piece 5b)
    bool networkMidiListed = false;   // Kalibre's own session's port in the lists (0129)

    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
    void look();                                               // for the ports there are now
    void change (const std::function<void (ControlSettings&)>&);
    void setNetworkMidi (bool);
    kf::String others() const;                                 // who's in the session, what's followed
    void timerCallback() override { if (isShowing()) update(); }
    std::shared_ptr<int> alive = std::make_shared<int> (0);    // for what's called later, once it's gone
};

} // namespace kal
