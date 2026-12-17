/*
    OfflineFxView - a clip's offline effects, open in the Devices tab
    (decision 0039). Each plug-in of the chain is loaded on its own (it
    isn't playing) with its window side by side, so its settings can be
    set before rendering. Done keeps the settings; Render keeps them and
    renders the clip through the chain.
*/

#pragma once

#include "Controller.h"
#include "DeviceInstance.h"
#include "Editors.h"
#include "Theme.h"
#include "UiJuce.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); the plug-ins' editors and its buttons JUCE's.
class OfflineFxView : public kf::ui::View
{
public:
    explicit OfflineFxView (Controller&);
    ~OfflineFxView() override;

    void open (Id clip);   // loads the chain's plug-ins
    void close();          // keeps their settings and lets them go
    Id shown() const { return clip; }

    void paint (kf::draw::Canvas&) override;
    void resized() override;

private:
    Controller& c;
    Id clip = 0;
    struct Slot
    {
        kf::String name;
        std::unique_ptr<DeviceInstance> plugin;
        editors::Owned editor;
        kf::draw::IntRect natural;
    };
    std::vector<std::unique_ptr<Slot>> slots;
    kf::ui::View strip;                       // the plug-ins' windows, side by side
    uikf::JuceChildren stripPart { strip };   // they're JUCE's (the plug-ins')
    theme::Viewport viewport;                 // Kalibre's own (0197 layer 4): scrolls them
    theme::HouseButton render { "Render", "Keep these settings and render the clip through its effects." };
    theme::HouseButton done { "Done", "Keep these settings and go back to the track's plug-ins." };
    uikf::JuceChildren jucePart { *this };
    void keepSettings();
};

} // namespace kal
