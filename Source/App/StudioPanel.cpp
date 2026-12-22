#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "StudioPanel.h"
#include "Maths.h"

#include "McpServer.h"
#include "NetworkMidi.h"
#include "Parts.h"
#include "Pen.h"
#include "Uikf.h"

namespace kal
{

StudioPanel::StudioPanel (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Studio");
    look();
    update();
    startTimer (500);
}

void StudioPanel::look()
{
    ins = ownmidi::inputPorts();     // Kalibre's own (0199 layer 7, piece 5b)
    outs = ownmidi::outputPorts();
    // Off the Mac, Kalibre's own network session is a port of its own (0129).
    networkMidiListed = networkmidi::ownPort();
    if (networkMidiListed)
        for (auto* list : { &ins, &outs })
            list->push_back ({ kf::String (networkmidi::portName()).toStdString(), kf::String (networkmidi::portId).toStdString() });
}

void StudioPanel::change (const std::function<void (ControlSettings&)>& f)
{
    auto s = c.studio;
    f (s);
    if (! (s == c.studio)) c.setStudio (s);
}

void StudioPanel::setNetworkMidi (bool on)
{
    if (on == c.studio.networkMidi) return;
    if (networkmidi::ownPort() != networkMidiListed || on != networkMidiListed)   // its port in the lists, or out of them
        kf::messages::post ([this, there = std::weak_ptr<int> (alive)] { if (! there.expired()) { look(); update(); } });
    if (! networkmidi::setEnabled (on)) c.say ("The network MIDI session couldn't be switched " + kf::String (on ? "on." : "off."), true);
    else if (! on) {}
    else if (networkmidi::ownPort())
        c.say ("Network MIDI is on as " + networkmidi::sessionName().quoted() + " (port " + kf::String (networkmidi::port())
               + "). On a Mac: Audio MIDI Setup > MIDI Studio > Network, choose it and click Connect; on an iPad, in the app's network MIDI. "
               + "It's " + networkmidi::portName().quoted() + " in the lists above, for the clock.");
    else c.say ("Network MIDI is on as " + networkmidi::sessionName().quoted() + ". Connect from the other device, then click Look Again.");
    change ([on] (ControlSettings& s) { s.networkMidi = on; });
}

kf::String StudioPanel::others() const
{
    kf::String p;
    if (c.engine.syncDevices.linkOn())
    {
        const int n = c.engine.syncDevices.linkPeers();
        p = n == 0 ? "No one else in the session yet." : n == 1 ? "1 other in the session." : kf::String (n) + " others in the session.";
    }
    if (c.studio.followClock.size() > 0 && c.engine.syncDevices.followedBpm() > 0)
        p << (p.isEmpty() ? "" : " ") << "Following " << kf::String (c.engine.syncDevices.followedBpm(), 2) << " BPM.";
    if (networkmidi::ownPort())
    {
        const int n = networkmidi::peers();
        p << (p.isEmpty() ? "" : " ") << "Network MIDI: " << (n == 0 ? kf::String ("no one connected yet.") : n == 1 ? kf::String ("1 connected.") : kf::String (n) + " connected.");
    }
    return p;
}

kf::ui::Part StudioPanel::shows()
{
    using namespace parts;
    const auto& s = c.studio;
    const int line = theme::px (24);
    const kf::String computer (ui::words().computer);

    const auto ticked = [&] (const kf::String& text, bool ControlSettings::* which, const kf::String& tip)
    {
        return tick ({ text, tip, s.*which, true, [this, which] (bool on) { change ([&] (ControlSettings& n) { n.*which = on; }); } }).high (line).inset (0, 2);
    };
    const auto labelled = [&] (const kf::String& label, Part p)
    {
        return row ({ small (label).wide (theme::px (70)), std::move (p).rest().inset (0, 2) }).high (line);
    };
    // One of the ports: its place in the list, None first; one that's away now is still chosen, and says so.
    const auto port = [&] (const kf::String& label, const std::vector<ownmidi::PortInfo>& list, std::string ControlSettings::* which, const kf::String& tip = {})
    {
        Choice ch;
        ch.items = { "None" };
        ch.chosen = 0;
        std::vector<std::string> ids { {} };
        for (auto& d : list)
        {
            if (! (s.*which).empty() && d.identifier == s.*which) ch.chosen = (int) ids.size();
            ids.push_back (d.identifier);
            ch.items.push_back (kf::String (d.name));
        }
        if (! (s.*which).empty() && ch.chosen == 0)
        {
            ch.chosen = (int) ids.size();
            ids.push_back (s.*which);
            ch.items.push_back ("Not Plugged In");
        }
        ch.tip = tip;
        ch.title = label;
        ch.onChange = [this, which, ids] (int i) { if (i >= 0 && i < (int) ids.size()) change ([&] (ControlSettings& n) { n.*which = ids[(size_t) i]; }); };
        return labelled (label, choice (std::move (ch)));
    };
    const auto number = [&] (const kf::String& label, const kf::String& title, int ControlSettings::* which, int least)
    {
        Field f;
        f.text = kf::String (s.*which);
        f.title = title;
        f.most = 5;
        f.only = "0123456789";
        f.onDone = [this, which, least] (const kf::String& t) { change ([&] (ControlSettings& n) { n.*which = kf::limit (least, 65535, t.getIntValue()); }); };
        return labelled (label, field (std::move (f)));
    };

    std::vector<Part> all { heading ("Sync").high (line), small ("Send to:").high (line) };
    for (auto& d : outs)
    {
        const bool on = std::find (s.clockOut.begin(), s.clockOut.end(), d.identifier) != s.clockOut.end();
        all.push_back (tick ({ kf::String (d.name), {}, on, true, [this, id = d.identifier] (bool now)
        {
            change ([&] (ControlSettings& n)
            {
                n.clockOut.erase (std::remove (n.clockOut.begin(), n.clockOut.end(), id), n.clockOut.end());
                if (now) n.clockOut.push_back (id);
            });
        } }).named ("clock to " + d.identifier).high (line).inset (0, 2));
    }
    if (outs.empty()) all.push_back (small ("No MIDI outputs found.").high (line));

    Choice rate { { "24 fps", "25 fps", "29.97 fps drop", "30 fps" }, s.mtcRate, {}, "Timecode" };
    rate.onChange = [this] (int i) { change ([i] (ControlSettings& n) { n.mtcRate = kf::largest (0, i); }); };
    Field reply;
    reply.text = kf::String (s.oscReplyHost);
    reply.title = "Reply to";
    reply.onDone = [this] (const kf::String& t) { change ([&] (ControlSettings& n) { n.oscReplyHost = t.trim().toStdString(); }); };
   #if KF_MAC
    const kf::String networkTip ("Switch on the Mac's network MIDI session, so an iPad or another computer can connect. It then shows up as a MIDI port.");
   #else
    const kf::String networkTip ("Switch on Kalibre's own network MIDI session, so an iPad or a Mac can connect to it as to a Mac's. "
                                 "It then shows up in the lists here as " + networkmidi::portName().quoted() + ".");
   #endif
    const kf::String copied ("Copied. ");
    const auto copy = [&] (const char* text, const char* tip, kf::String (*what)(), const kf::String& then)
    {
        return column ({ button ({ text, tip, [this, what, then] { kf::ui::clipboard().copyText (what()); c.say (then); } })
                             .high (theme::px (28)).ownWidth(), gap (theme::px (4)) });
    };

    const std::vector<Part> rest {
        ticked ("Clock and Song Position", &ControlSettings::sendClock, "Send 24 clock pulses a beat, with Start, Stop and Song Position, to the ports ticked above."),
        ticked ("Timecode (MTC)", &ControlSettings::sendMtc, "Send MIDI timecode to the same ports, for video and other machines that follow time rather than beats."),
        labelled ("Timecode", choice (std::move (rate))),
        port ("Follow", ins, &ControlSettings::followClock, "Follow another machine's clock: its tempo, Start, Stop and Song Position move Kalibre."),
        port ("Chase MTC", ins, &ControlSettings::followMtc, "Chase timecode from a video machine or another computer: Kalibre starts, stops and locates with it."),
        ticked ("Machine Control (MMC)", &ControlSettings::sendMmc, "Send start, stop and locate as MIDI Machine Control to the ports ticked above: recorders and other software follow."),
        ticked ("Obey Machine Control", &ControlSettings::followMmc, "Play, stop, locate and record when another machine sends MIDI Machine Control."),
        tick ({ "Network MIDI", networkTip, s.networkMidi, networkmidi::available(), [this] (bool on) { setNetworkMidi (on); } }).high (line).inset (0, 2),
        ticked ("Ableton Link", &ControlSettings::link, "Share the tempo, and start on the same bar, with Live, apps and other computers on the network."),
        ticked ("Share Start and Stop", &ControlSettings::linkStartStop, "With Link on: Play and Stop here start and stop the others in the session, and theirs start and stop Kalibre."),
        small (others()).high (line - 8),
        gap (8),

        heading ("Control Surface").high (line),
        port ("Mackie in", ins, &ControlSettings::mackieIn),
        port ("Mackie out", outs, &ControlSettings::mackieOut),
        port ("HUI in", ins, &ControlSettings::huiIn),
        port ("HUI out", outs, &ControlSettings::huiOut),
        ticked ("OSC", &ControlSettings::oscOn, {}),
        number ("Listen on", "OSC port", &ControlSettings::oscPort, 1),
        labelled ("Reply to", field (std::move (reply))),
        number ("Reply port", "Reply port", &ControlSettings::oscReplyPort, 1),
        gap (theme::px (6)),
        button ({ "Look Again", "Look again for MIDI ports plugged in since.", [this] { look(); }, true, false, theme::controlHeight }).high (theme::px (28)).ownWidth(),
        gap (line),

        heading ("AI Agents (MCP)").named ("agents").high (line),
        ticked ("Let AI Agents Control Kalibre", &ControlSettings::mcpOn,
                "AI agents on this " + computer + " (Claude and others that speak MCP) can look at the song and change it: "
                "make tracks, add plug-ins, write clips and notes. Each change is one undo step, said in the message line. "
                "Nothing from another computer can reach it."),
        number ("Port", "AI agents' port", &ControlSettings::mcpPort, 1024),
        small (c.agentsListening > 0 ? "Listening on this " + computer + ", port " + kf::String (c.agentsListening) + "." : kf::String ("Off.")).high (line),
        copy ("Copy Setup for Claude Desktop", "Copies what to paste into Claude Desktop's settings (Settings > Developer > Edit Config), so it can reach Kalibre.",
              &McpServer::desktopSetup,
              copied + "In Claude Desktop: Settings > Developer > Edit Config, paste it in (inside any \"mcpServers\" there already), save, and open Claude again."),
        copy ("Copy Command for Claude Code", "Copies the command that tells Claude Code how to reach Kalibre.", &McpServer::claudeCodeSetup,
              copied + "Paste it into " + ui::words().terminal + " and press " + ui::words().returnKey + ": Claude Code can then reach Kalibre."),
    };
    all.insert (all.end(), rest.begin(), rest.end());
    return column (std::move (all));
}

kf::draw::IntRect StudioPanel::room() const { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (theme::px (4), theme::px (4)); }

int StudioPanel::preferredHeight() const { return theme::px (24) * (28 + (int) outs.size()) + theme::px (200); }

int StudioPanel::agentsTop() const
{
    const auto* v = find ("agents");
    return v != nullptr ? (int) v->bounds().y - theme::px (10) : 0;
}

void StudioPanel::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
}

} // namespace kal
