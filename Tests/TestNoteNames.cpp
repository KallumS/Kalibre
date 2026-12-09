// Notes are named with middle C (60) as C3, as the musician's keyboard names
// it (decision 0146): the key their keyboard calls C3 is called C3 in Kalibre.
#include "Check.h"
#include "Articulations.h"
#include "DrumPads.h"
#include "Harmony.h"
#include "Library.h"
#include "NoteNames.h"

using namespace kal;

TEST ("note names: middle C (60) is C3 everywhere, as the musician's keyboard names it (0146)")
{
    CHECK_EQ (notes::middleCOctave, 3);
    CHECK_EQ (notes::name (60), std::string ("C3"));
    CHECK_EQ (notes::name (0), std::string ("C-2"));
    CHECK_EQ (notes::name (127), std::string ("G8"));
    CHECK_EQ (notes::name (69), std::string ("A3"));
    CHECK_EQ (notes::name (59), std::string ("B2"));
    CHECK_EQ (library::noteName (60, 0), std::string ("C3"));
    CHECK_EQ (library::noteName (57, -12), std::string ("A2 -12"));
    CHECK_EQ (drumpads::noteName (60), std::string ("C3"));
    ScaleChoice s;   // C Major
    CHECK_EQ (harmony::noteName (s, 60), std::string ("C3"));
    CHECK_EQ (harmony::noteName (s, 48), std::string ("C2"));
    Articulation a;
    a.keyswitch = 60;
    a.keyswitchVelocity = 127;
    CHECK_EQ (articulations::describe (a), std::string ("C3"));
}

TEST ("note names: read back as they're shown")
{
    CHECK_EQ (notes::parse ("C3"), 60);
    CHECK_EQ (notes::parse ("c3"), 60);
    CHECK_EQ (notes::parse ("F#5"), 90);
    CHECK_EQ (notes::parse ("Bb2"), 58);
    CHECK_EQ (notes::parse ("E\xe2\x99\xad 4"), 75);
    CHECK_EQ (notes::parse ("C-2"), 0);
    CHECK_EQ (notes::parse ("G8"), 127);
    CHECK_EQ (notes::parse ("G#8"), -1);
    CHECK_EQ (notes::parse ("H3"), -1);
    CHECK_EQ (notes::parse ("C"), -1);
    CHECK_EQ (notes::parse ("C3x"), -1);
    for (int p = 0; p < 128; ++p) CHECK_EQ (notes::parse (notes::name (p)), p);
}
