/*
    kf::plugins::Plugin - a plug-in Kalibre hosts itself (a VST3, an Audio
    Unit, a CLAP), as one of Kalibre's own processors (stage 6, decision 0199,
    layer 4; docs/framework/plugins.md).

    A processor (kf::audio::Processor: its sound, MIDI, parameters, programs,
    state, latency) and what a hosted plug-in has besides, as JUCE's
    AudioPluginInstance has it: how the plug-in list knows it, its parameters
    in the plug-in's own groups, a bypass parameter of its own, its sample
    rate and block size, whether it's rendering offline, and whether it has a
    window. Until Kalibre's graph is its own, Kalibre's hosts hand it to JUCE's
    graph held as the built-in devices are (kal::OwnProcessor).

    PluginParameter is a hosted plug-in's parameter with JUCE's hosted
    parameter's words: "On" and "Off" for a switch, else the number, and the
    same read back.

    No JUCE.
*/
#pragma once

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
    // A block while bypassed: false if it has no way of its own, and whoever plays it
    // passes the sound through as for any processor.
    virtual bool processBlockBypassed (audio::Buffer<float>& audio, midi::Buffer& midi) { (void) audio; (void) midi; return false; }

    // Rendering faster than real time (a bounce): set by whoever plays it, before prepareToPlay.
    virtual void setNonRealtime (bool offline) noexcept { nonRealtime = offline; }
    bool isNonRealtime() const noexcept { return nonRealtime.load(); }

    // The rate and block size it was last set up for.
    double getSampleRate() const noexcept { return rate.load(); }
    int getBlockSize() const noexcept { return block.load(); }
    void setRateAndBlockSize (double sampleRate, int blockSize) noexcept { rate = sampleRate; block = blockSize; }

    // Whether it has a window of its own.
    virtual bool hasWindow() const { return false; }

private:
    ParameterGroup tree;
    bool given = false;
    std::atomic<bool> nonRealtime { false };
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
