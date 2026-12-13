// opusfile, Kalibre's own copy (OpusSettings.h says how and why): the files
// JUCE builds to read Opus (juce_audio_formats_opusfile.c), not libopusenc,
// its writer. It reads its pages with Kalibre's libogg (KfOgg.c).
#include "OpusSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "juce_audio_formats/codecs/opus/opusfile/src/info.c"
#include "juce_audio_formats/codecs/opus/opusfile/src/internal.c"
#include "juce_audio_formats/codecs/opus/opusfile/src/opusfile.c"
#include "juce_audio_formats/codecs/opus/opusfile/src/stream.c"
#include "juce_audio_formats/codecs/opus/opusfile/src/http.c"
