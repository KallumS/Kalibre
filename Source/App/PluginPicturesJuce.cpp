// The plug-in pictures' JUCE half (PluginPicturesJuce.h): the tests' and the tools'.
#include "PluginPicturesJuce.h"

#include "DrawJuce.h"
#include "EditorsJuce.h"
#include "Maths.h"
#include "PluginViewEditor.h"

namespace kal::pictures
{
// The window's native view and where `c` is in it (the same on every system).
kf::draw::Image grabNative (juce::Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr || ! c.isShowing()) return {};
    auto& top = peer->getComponent();
    const auto r = top.getLocalArea (&c, c.getLocalBounds());
    return grabNativeIn (peer->getNativeHandle(), { r.getX(), r.getY(), r.getWidth(), r.getHeight() }, top.getWidth());
}

kf::draw::Image grab (juce::Component& c)
{
    // A plug-in's window held straight in a window of Kalibre's own (0199 layer 4): the view it draws in.
    // (A view of Kalibre's own since 0199 layer 7, piece 6: wherever it's carried, the view it draws in.)
    if (auto* own = dynamic_cast<PluginViewEditor*> (editors::panelOf (&c)); own != nullptr && own->pluginView().area().handle() != nullptr)
        return grabNativeView (own->pluginView().area().handle());
    auto img = grabNative (c);
    if (img.isValid() && ! looksBlank (img)) return img;
    // What Kalibre draws itself: its own devices, and windows the screen can't be read for.
    const float scale = kf::largest (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (&c)
                                    * (float) juce::Desktop::getInstance().getDisplays().getDisplayForRect (c.getScreenBounds())->scale);
    auto drawn = kfImageOf (c.createComponentSnapshot (c.getLocalBounds(), true, scale));
    if (drawn.isValid() && ! looksBlank (drawn)) return drawn;
    return img.isValid() ? img : drawn;
}

} // namespace kal::pictures
