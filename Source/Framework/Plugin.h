/*
    kf::plugins::Plugin - a plug-in Kalibre hosts itself (a VST3, an Audio
    Unit, a CLAP), as one of Kalibre's own processors (stage 6, decision 0199,
    layer 4; docs/framework/plugins.md).

    A processor (kf::audio::Processor: its sound, MIDI, parameters, programs,
    state, latency) and what a hosted plug-in has besides, as JUCE's
    AudioPluginInstance has it: how the plug-in list knows it, its parameters
    in the plug-in's own groups, a bypass parameter of its own, its sample
    rate and block size, whether it's rendering offline, and whether it has a
    window. Kalibre's graph holds it as it holds the built-in devices
    (kal::DeviceInstance).

    PluginView is its own window (0199 layer 4): the plug-in draws in a view
    the system embeds (kf::ui::NativeChild), which Kalibre's window puts
    where it shows it; its size in the window's points, the plug-in's own
    told as it changes, Kalibre's within what the plug-in allows.

    PluginParameter is a hosted plug-in's parameter with JUCE's hosted
    parameter's words: "On" and "Off" for a switch, else the number, and the
    same read back.

    No JUCE.
*/
#pragma once

#include "NativeChild.h"
#include "PluginDescription.h"
#include "Processor.h"

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace kf::plugins
{
// Its parameters in the plug-in's own groups (a VST3's units, an AU's clumps), as JUCE's
// AudioProcessorParameterGroup: a parameter's place is its place in the tree, read
// depth first.
struct ParameterGroup
{
    String id, name, separator;
    struct Node
    {
        audio::Parameter* parameter = nullptr;
        std::unique_ptr<audio::Parameter> owned;   // until the plug-in takes it (setParameterTree)
        std::unique_ptr<ParameterGroup> group;
    };
    std::vector<Node> children;

    void add (std::unique_ptr<audio::Parameter> p)
    {
        Node n;
        n.parameter = p.get();
        n.owned = std::move (p);
        children.push_back (std::move (n));
    }
    ParameterGroup& addGroup (String groupId, String groupName, String groupSeparator)
    {
        Node n;
        n.group = std::make_unique<ParameterGroup>();
        n.group->id = std::move (groupId);
        n.group->name = std::move (groupName);
        n.group->separator = std::move (groupSeparator);
        children.push_back (std::move (n));
        return *children.back().group;
    }
};

// A hosted plug-in's parameter: JUCE's AudioPluginInstance::Parameter's words.
class PluginParameter : public audio::Parameter
{
public:
    using audio::Parameter::Parameter;
    String getText (float value, int maximumLength) const override;
    float getValueForText (const String& text) const override;
};

// A plug-in's own window: what it draws in, and its size. Deleted, the plug-in
// is told its window has gone (while the view it drew in is still where it was:
// 0186), then the view goes.
class PluginView
{
public:
    virtual ~PluginView() = default;
    ui::NativeChild& area() { return child; }

    // Its size now, in the window's points.
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool resizable() const = 0;
    // The nearest size to w by h it allows (its own, when it can't be resized).
    virtual void allowed (int& w, int& h) = 0;
    // Made this size by Kalibre: the plug-in told.
    virtual void resize (int w, int h) = 0;
    // The plug-in resized itself: whoever shows it follows.
    std::function<void (int w, int h)> onResized;
    // Shown shrunk to fit where it is (the rack's), so neither how small that is nor how much
    // screen is below it is a reason to change size. Some ask to all the same, of themselves, and
    // their holder refuses (every plug-in opened, UAT 22 December): HALion 7 to be just as tall as the
    // screen has room for, most of it cut off; Melodya to be the size it's shown at, then shrunk
    // again from there, down to nothing.
    bool shownToFit = false;
    bool onlyForBeingShrunk (int w, int h) const
    {
        if (! shownToFit || (w == width() && h == height())) return false;
        const float s = child.shrunkTo();
        const auto near = [] (float a, float b) { return a > b - 2.0f && a < b + 2.0f; };
        if (s < 0.99f && near ((float) w, (float) width() * s) && near ((float) h, (float) height() * s)) return true;
        return h < height() && child.hadRoomBelow (h);   // growing to that height cuts nothing off (Build 937)
    }
    // Zoomed by Kalibre (the rack's, a bounce's view): false if it can't be, and its holder scales it.
    virtual bool setScale (float) { return false; }
    // What's shown around it where it doesn't fill its place (ARGB): JUCE's hosting's colour for its kind.
    virtual std::uint32_t background() const { return 0xff000000; }
    // What JUCE's editor forwarded: the wheel, and the keys' focus.
    virtual void wheel (float) {}
    virtual void focus (bool) {}

private:
    ui::NativeChild child;   // declared before any derived view's members: goes last
};

class Plugin : public audio::Processor
{
public:
    // How the plug-in list knows it (its format, file or identifier, maker, kind...).
    virtual plugins::Description describePlugin() const = 0;

    // Its parameters given in its groups: each added, in the tree's order (depth
    // first), as JUCE's setHostedParameterTree numbers them.
    // Given again, the old ones go (as JUCE's setHostedParameterTree), and whoever holds it is told.
    void setParameterTree (ParameterGroup t)
    {
        const bool again = ! getParameters().empty() || given;
        if (again) clearParameters();
        tree = std::move (t);
        take (tree);
        given = true;
        if (again && parametersReplaced) parametersReplaced();
    }
    std::function<void()> parametersReplaced;   // set by whoever holds it
    const ParameterGroup& parameterTree() const noexcept { return tree; }

    // Its own bypass parameter, if it has one.
    virtual audio::Parameter* getBypassParameter() const { return nullptr; }
    // A block while bypassed, and rendering faster than real time: every processor's
    // (Processor.h), asked of a plug-in's own bypass only when it has one.

    // The rate and block size it was last set up for.
    double getSampleRate() const noexcept { return rate.load(); }
    int getBlockSize() const noexcept { return block.load(); }
    void setRateAndBlockSize (double sampleRate, int blockSize) noexcept { rate = sampleRate; block = blockSize; }

    // Whether it has a window of its own.
    virtual bool hasWindow() const { return false; }
    // Its window opened: null if it has none, or it couldn't be made. One at a time.
    virtual std::unique_ptr<class PluginView> openView() { return nullptr; }

    // ARA (Melodyne and others; 0199 layer 4), on the message thread. Its ARA factory
    // (an ARA::ARAFactory*, as its module gives it, valid while it lives), null if it
    // has none or this build hosts no ARA. Then joined to a document (an
    // ARADocumentControllerRef) in these roles: its ARAPlugInExtensionInstance*, null
    // if it won't be. kf leaves ARA's own types to whoever uses them.
    virtual const void* araFactory() { return nullptr; }
    virtual const void* joinAraDocument (const void* documentController, std::uint32_t knownRoles, std::uint32_t assignedRoles)
    {
        (void) documentController; (void) knownRoles; (void) assignedRoles;
        return nullptr;
    }

private:
    ParameterGroup tree;
    bool given = false;
    std::atomic<double> rate { 0.0 };
    std::atomic<int> block { 0 };

    void take (ParameterGroup& g)
    {
        for (auto& n : g.children)
        {
            if (n.owned != nullptr) addParameter (std::move (n.owned));
            if (n.group != nullptr) take (*n.group);
        }
    }
};
} // namespace kf::plugins
