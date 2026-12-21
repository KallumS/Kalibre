/*
    StudioPanel - the Studio window (File > Studio): how this Mac's other gear is
    connected (decisions 0034, 0035). MIDI clock and timecode out, a clock to
    follow, Ableton Link, a Mackie Control surface's ports, and OSC. Saved
    with the app, so every song uses the same studio.
*/

#pragma once

#include "OwnMidi.h"
#include "OwnedArray.h"
#include "Maths.h"
#include "Controller.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its ticks and buttons Kalibre's own (layer 4).
class StudioPanel : public kf::ui::View, private kf::Timer
{
public:
    explicit StudioPanel (Controller&);
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    int preferredHeight() const;
    int agentsTop() const { return agentsOn.getY() - kf::roundToInt (theme::px (24) * 1.5f); }   // where AI Agents begins

private:
    Controller& c;
    std::vector<ownmidi::PortInfo> ins, outs;   // Kalibre's own port lists (0199 layer 7, piece 5b)
    kf::OwnedArray<theme::TickBox> clockOuts;
    theme::TickBox sendClock { "Clock and Song Position" }, sendMtc { "Timecode (MTC)" };
    theme::ComboBox mtcRate, follow, mackieIn, mackieOut, followMtc, huiIn, huiOut;
    theme::TickBox sendMmc { "Machine Control (MMC)" }, followMmc { "Obey Machine Control" }, networkMidi { "Network MIDI" };
    bool networkMidiListed = false;   // Kalibre's own session's port in the lists (0129)
    theme::TickBox link { "Ableton Link" }, linkStartStop { "Share Start and Stop" };
    theme::TickBox oscOn { "OSC" };
    theme::TextBox oscPort, replyHost, replyPort;
    theme::HouseButton rescan { "Look Again", "Look again for MIDI ports plugged in since." };
    kf::String peers;

    // AI agents through MCP (decision 0099).
    theme::TickBox agentsOn { "Let AI Agents Control Kalibre" };
    theme::TextBox agentsPort;
    theme::HouseButton copyDesktop { "Copy Setup for Claude Desktop",
                                     "Copies what to paste into Claude Desktop's settings (Settings > Developer > Edit Config), so it can reach Kalibre." };
    theme::HouseButton copyCode { "Copy Command for Claude Code", "Copies the command that tells Claude Code how to reach Kalibre." };
    kf::String agentsStatus;
    kf::draw::IntRect agentsStatusArea;

    void build();
    void store();
    void timerCallback() override;
    std::vector<std::pair<kf::String, kf::draw::IntRect>> headings;
    std::shared_ptr<int> alive = std::make_shared<int> (0);   // for what's called later, once it's gone
    uikf::Children jucePart { *this };
};

} // namespace kal
