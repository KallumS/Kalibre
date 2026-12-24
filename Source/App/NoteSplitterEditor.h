/*
    NoteSplitterEditor - the Note Splitter's panel in the rack (decision 0083):
    how many outputs, and the track each goes to; New Tracks makes a track
    for every output without one, under the splitter's track.
*/

#pragma once

#include "Messages.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Controller.h"
#include "Declared.h"
#include "NoteSplitter.h"
#include "Theme.h"

namespace kal
{

class NoteSplitterEditor : public DevicePanel, private kf::ChangeListener
{
public:
    // `held` is the splitter as the engine holds it (its DeviceInstance), `p` the splitter itself.
    NoteSplitterEditor (DeviceInstance& held, NoteSplitterProcessor& p, Controller&);
    ~NoteSplitterEditor() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override { body.setBounds (localBounds()); }
    void refresh();

    // Which output says what (tests): "Top note", "2nd note down", ..., "Bottom note".
    static kf::String noteName (int output, int outputs);

private:
    NoteSplitterProcessor& proc;
    Controller& c;
    Id device() const { return proc.deviceId.load(); }
    void chooseTrack (int output);
    // What's in it, said each time (kf::ui::Declared, 0209).
    struct Body : public kf::ui::Declared
    {
        explicit Body (NoteSplitterEditor& e) : of (e) {}
        kf::ui::Part shows() override { return of.shows(); }
        NoteSplitterEditor& of;
    };
    kf::ui::Part shows();
    Body body { *this };
    int shown = -1;   // how many outputs it was last made tall enough for
    void changeListenerCallback (kf::ChangeBroadcaster*) override { refresh(); }
};

} // namespace kal
