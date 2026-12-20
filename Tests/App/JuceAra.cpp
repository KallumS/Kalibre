// JUCE's hosting's plug-in given to Kalibre's ARA: JuceAra.h says what it's for.
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE: built only while JUCE is here
#if KALIBRE_TESTS_ASK_JUCE
#include "JuceAra.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX

#if KALIBRE_HOSTS_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <ARA_API/ARAVST3.h>
#if KF_MAC
 #include <AudioToolbox/AudioToolbox.h>
 #include <ARA_API/ARAAudioUnit.h>
#endif

namespace kal::testing
{
using namespace juce;

AraPlugin juceAra (AudioPluginInstance& instance)
{
    AraPlugin p;

    // JUCE's createARAFactoryAsync: the factory JUCE's hosting set up, held while it's held.
    p.factory = [&instance] (std::function<void (std::shared_ptr<const void>)> then)
    {
        auto give = [then = std::move (then)] (ARAFactoryWrapper wrapper)
        {
            if (wrapper.get() == nullptr) { then (nullptr); return; }
            auto held = std::make_shared<ARAFactoryWrapper> (std::move (wrapper));
            then (std::shared_ptr<const void> (held, held->get()));
        };
        if (auto* araClient = instance.getARAClient())
            araClient->createARAFactoryAsync (std::move (give));
        else
            give (ARAFactoryWrapper {});
    };

    // JUCE's bindDocumentToPluginInstance: through VST3's component, else the Audio Unit.
    p.join = [&instance] (const void* documentController, std::uint32_t knownRoles, std::uint32_t assignedRoles) -> const void*
    {
        const auto dc = (ARA::ARADocumentControllerRef) documentController;
        const auto known = (ARA::ARAPlugInInstanceRoleFlags) knownRoles;
        const auto assigned = (ARA::ARAPlugInInstanceRoleFlags) assignedRoles;

        if (auto* vst3Client = instance.getVST3Client())
        {
            auto* iComponentPtr = vst3Client->getIComponentPtr();
            static const Steinberg::TUID entryPoint2 = INLINE_UID (0xCD9A5913, 0xC9EB46D7, 0x96CA53AD, 0xD1DB89F5);   // ARA::IPlugInEntryPoint2
            void* found = nullptr;
            if (iComponentPtr != nullptr && iComponentPtr->queryInterface (entryPoint2, &found) == Steinberg::kResultOk && found != nullptr)
            {
                auto* araEntryPoint = static_cast<ARA::IPlugInEntryPoint2*> (found);
                const auto* bound = araEntryPoint->bindToDocumentControllerWithRoles (dc, known, assigned);
                araEntryPoint->release();
                return bound;
            }
        }

       #if KF_MAC
        if (auto* auClient = instance.getAudioUnitClient())
        {
            auto audioUnit = auClient->getAudioUnitHandle();
            auto propertySize = (UInt32) sizeof (ARA::ARAAudioUnitPlugInExtensionBinding);
            const auto expectedPropertySize = propertySize;
            ARA::ARAAudioUnitPlugInExtensionBinding audioUnitBinding { ARA::kARAAudioUnitMagic, dc, nullptr, known, assigned };
            auto status = AudioUnitGetProperty (audioUnit, ARA::kAudioUnitProperty_ARAPlugInExtensionBindingWithRoles,
                                                kAudioUnitScope_Global, 0, &audioUnitBinding, &propertySize);
            if (status == noErr
                && propertySize == expectedPropertySize
                && audioUnitBinding.inOutMagicNumber == ARA::kARAAudioUnitMagic
                && audioUnitBinding.inDocumentControllerRef == dc
                && audioUnitBinding.outPlugInExtension != nullptr)
                return audioUnitBinding.outPlugInExtension;
        }
       #endif

        return nullptr;
    };
    return p;
}

std::unique_ptr<AraSession> startJuceAra (AudioPluginInstance& plugin, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped)
{
    PluginDescription d;
    plugin.fillInPluginDescription (d);
    if (! d.hasARAExtension) return nullptr;
    return startAraHere (juceAra (plugin), archive, std::move (onReady), std::move (whilePluginStopped));
}
} // namespace kal::testing

#else

namespace kal::testing
{
AraPlugin juceAra (juce::AudioPluginInstance&) { return {}; }
std::unique_ptr<AraSession> startJuceAra (juce::AudioPluginInstance&, const std::string&, std::function<void()>, WhilePluginStopped) { return nullptr; }
} // namespace kal::testing

#endif

#endif // KALIBRE_TESTS_ASK_JUCE
