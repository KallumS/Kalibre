// The players' own lists (and UVI's soundbanks) read where they keep them (decision 0183). On a computer without
// SINE, Kontakt or Engine, each says so and nothing is found; on one with them (the
// musician's Mac), what's read is checked.
#include "Check.h"
#include "JuceForTests.h"   // JUCE, which Kalibre's headers no longer bring (an API move)

#include "Patches.h"
#include "PatchSources.h"

using namespace kal;
using namespace juce;

TEST ("patches: the players' lists read as they are, never written")
{
    const auto sineDb = patchsources::sineDatabase(), kontaktDb = patchsources::kontaktDatabase();
    const auto sineWhen = sineDb.getLastModificationTime(), kontaktWhen = kontaktDb.getLastModificationTime();
    const auto found = patchsources::scan ({});
    CHECK (found.said.size() >= 4);   // and the articulation maps, when a folder of them is found
    std::map<patches::Player, int> count;
    for (auto& p : found.patches)
    {
        ++count[p.player];
        CHECK (! p.name.empty());
        if (p.player == patches::Player::Sine) CHECK (! p.sineId.empty() && p.file.empty());
        if (p.player == patches::Player::Kontakt) CHECK (String (p.file).endsWithIgnoreCase (".nki"));
        if (p.player == patches::Player::Engine) CHECK (String (p.file).endsWithIgnoreCase (".epi"));
        if (p.player == patches::Player::Uvi) CHECK (String (p.file).endsWithIgnoreCase (".ufs") && ! String (p.file).containsIgnoreCase ("TagLibrary"));
    }
    if (sineDb.existsAsFile()) CHECK (count[patches::Player::Sine] > 0);
    else CHECK_EQ (count[patches::Player::Sine], 0);
    if (kontaktDb.existsAsFile()) CHECK (count[patches::Player::Kontakt] > 0);
    // Read only: neither database touched.
    CHECK (sineDb.getLastModificationTime() == sineWhen);
    CHECK (kontaktDb.getLastModificationTime() == kontaktWhen);
    for (auto& line : found.said) std::printf ("    %s\n", line.toRawUTF8());

    // Each Engine patch found makes a state with its own path in it.
    for (auto& p : found.patches)
        if (p.player == patches::Player::Engine)
        {
            MemoryBlock m;
            CHECK (File (String (p.file)).loadFileAsData (m));
            const std::string epi ((const char*) m.getData(), m.getSize());
            const auto lib = patches::engineLibraryId (epi);
            CHECK (! lib.empty());
            const auto state = patches::engineState (epi, lib + "/instruments/x.epi");
            CHECK_EQ (patches::enginePatchPath (state), lib + "/instruments/x.epi");
            break;
        }
}
