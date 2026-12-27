/*
    PluginViewEditor - a plug-in Kalibre hosts itself, its own window
    (kf::plugins::PluginView, 0199 layer 4) as the device's panel
    (DevicePanel, 0199 layer 7, piece 5c, step 5), for the rack, its zoom and
    the windows.

    A view of Kalibre's own since piece 6, step 4: the view the system draws the
    plug-in in (its NativeChild) is its child, filling it, put in whatever
    window it's in by that window (a window of Kalibre's own, or JUCE's carrying
    it, as uikf::JuceView places what the system draws). Its size is the
    plug-in's: the plug-in's own changes reach it (and the window holding it
    follows), and a size it's given is passed on within what the plug-in allows
    (its constrainer).
*/
#pragma once

#include "DevicePanel.h"
#include "KeptViews.h"
#include "Plugin.h"

#include <algorithm>
#include <functional>
#include <memory>

namespace kal
{

class PluginViewEditor final : public DevicePanel, private kf::ui::BoundsConstrainer
{
public:
    PluginViewEditor (DeviceInstance& holder, std::unique_ptr<kf::plugins::PluginView> v)
        : DevicePanel (holder), view (std::move (v))
    {
        setOpaque (true);
        setConstrainer (this);
        setResizable (view->resizable(), false);
        add (view->area());
        setSize (std::max (1, view->width()), std::max (1, view->height()));
        view->onResized = [this] (int w, int h)
        {
            const bool was = fromPlugin;
            fromPlugin = true;
            setSize (std::max (1, w), std::max (1, h));
            fromPlugin = was;
        };
    }

    ~PluginViewEditor() override { closing(); }

    // The plug-in told its window's gone, while its view is still where it was (0186); then the view.
    void closing() override
    {
        if (view == nullptr) return;
        view->onResized = nullptr;
        if (! KeptViews::keep (device, view)) view.reset();
    }

    kf::plugins::PluginView& pluginView() { return *view; }

    void paint (kf::draw::Canvas& c) override
    {
        c.setColour (kf::draw::Colour (view != nullptr ? view->background() : 0xff000000u));
        c.fillAll();
    }
    void resized() override
    {
        if (view == nullptr) return;
        // What holds it first: some put their view where its height says (DS Thorn, UAT 22 December).
        view->area().setBounds (localBounds());
        if (! fromPlugin) view->resize (getWidth(), getHeight());
        view->area().setBounds (localBounds());
    }
    void setScaleFactor (float s) override
    {
        if (view == nullptr || ! view->setScale (s)) DevicePanel::setScaleFactor (s);
    }
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel& w) override { if (view != nullptr) view->wheel (w.deltaY); }
    void focusGained() override { if (view != nullptr) view->focus (true); }
    void focusLost() override { if (view != nullptr) view->focus (false); }

private:
    std::unique_ptr<kf::plugins::PluginView> view;
    bool fromPlugin = false;

    void checkBounds (kf::draw::IntRect& bounds, const kf::draw::IntRect&, const kf::draw::IntRect&, bool, bool, bool, bool) override
    {
        int w = bounds.getWidth(), h = bounds.getHeight();
        if (view != nullptr) view->allowed (w, h);
        if (w != bounds.getWidth() || h != bounds.getHeight()) bounds.setSize (w, h);
    }
};

} // namespace kal
