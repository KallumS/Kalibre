/*
    PluginViewEditor - a plug-in Kalibre hosts itself, its own window
    (kf::plugins::PluginView, 0199 layer 4) as a JUCE editor, for what still
    takes editors until stage 6 ends (JUCE's graph, editors::open, the rack's
    zoom).

    In a window of Kalibre's own the window holds the plug-in's view straight,
    a view the system embeds (kal::PluginWindow): no JUCE between. Anywhere
    else (JUCE's windows with KALIBRE_JUCE_WINDOWS=on, a test's backdrop) this
    puts the view in its own JUCE peer itself, over where it is, as JUCE's
    NSViewComponent did. Its size is the plug-in's: the plug-in's own changes
    reach it (and the window holding it follows), and a size it's given is
    passed on within what the plug-in allows (its constrainer).
*/
#pragma once

#include "Plugin.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <functional>
#include <memory>

namespace kal
{

class PluginViewEditor final : public juce::AudioProcessorEditor, private juce::ComponentMovementWatcher,
                               private juce::ComponentBoundsConstrainer
{
public:
    PluginViewEditor (juce::AudioProcessor& holder, std::unique_ptr<kf::plugins::PluginView> v)
        : AudioProcessorEditor (holder), ComponentMovementWatcher (this), view (std::move (v))
    {
        setOpaque (true);
        setConstrainer (this);
        setResizable (view->resizable(), false);
        setSize (std::max (1, view->width()), std::max (1, view->height()));
        view->onResized = [this] (int w, int h)
        {
            const juce::ScopedValueSetter<bool> told (fromPlugin, true);
            setSize (std::max (1, w), std::max (1, h));
        };
        setVisible (true);
    }

    ~PluginViewEditor() override
    {
        processor.editorBeingDeleted (this);
        view->onResized = nullptr;
        view.reset();   // the plug-in told its window's gone, while its view is still where it was (0186); then the view
    }

    kf::plugins::PluginView& pluginView() { return *view; }

    // Held straight by a window of Kalibre's own (PluginWindow): it's placed there, not by this.
    void holdStraight (bool straight)
    {
        if (straight == straightIn) return;
        if (straight && placedInPeer) view->area().hostIn (nullptr, {}, false);
        placedInPeer = false;
        straightIn = straight;
        view->area().setPixelsPerPoint (0);
        if (! straight) place();
    }
    bool heldStraight() const { return straightIn; }
    // Where its view is on the screen: told by the window holding it straight, else its own place.
    std::function<juce::Rectangle<int>()> whereHeld;
    juce::Rectangle<int> viewOnScreen() const
    {
        if (straightIn && whereHeld) return whereHeld();
        return getScreenBounds();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (view->background())); }
    void resized() override
    {
        if (! fromPlugin) view->resize (getWidth(), getHeight());
        place();
    }
    void setScaleFactor (float s) override
    {
        if (! view->setScale (s)) AudioProcessorEditor::setScaleFactor (s);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { view->wheel (w.deltaY); }
    void focusGained (FocusChangeType) override { view->focus (true); }
    void focusLost (FocusChangeType) override { view->focus (false); }

private:
    std::unique_ptr<kf::plugins::PluginView> view;
    bool fromPlugin = false, straightIn = false, placedInPeer = false;

    void checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>&, const juce::Rectangle<int>&, bool, bool, bool, bool) override
    {
        int w = bounds.getWidth(), h = bounds.getHeight();
        view->allowed (w, h);
        if (w != bounds.getWidth() || h != bounds.getHeight()) bounds.setSize (w, h);
    }

    using ComponentMovementWatcher::componentMovedOrResized;
    void componentMovedOrResized (bool, bool) override { place(); }
    void componentPeerChanged() override { place(); }
    using ComponentMovementWatcher::componentVisibilityChanged;
    void componentVisibilityChanged() override { place(); }

    // In its own peer, over where it is (unless a window of Kalibre's own holds it).
    void place()
    {
        if (straightIn || view == nullptr) return;
        auto& a = view->area();
        auto* peer = getPeer();
        if (peer == nullptr)
        {
            if (placedInPeer) a.hostIn (nullptr, {}, false);
            placedInPeer = false;
            return;
        }
        const auto r = peer->getComponent().getLocalArea (this, getLocalBounds());
        a.setPixelsPerPoint ((float) peer->getPlatformScaleFactor());
        a.hostIn (peer->getNativeHandle(), { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() }, isShowing());
        placedInPeer = true;
    }
};

} // namespace kal
