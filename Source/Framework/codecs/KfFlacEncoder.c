// FLAC's encoder, Kalibre's own copy (CodecSettings.h says how and why): the
// files of JUCE's first FLAC unit (juce_audio_formats_flac_1.c), in its
// order, for writing FLAC (0195, layer 6). Windows' UTF-8 helpers are
// already in KfFlac.c.
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "juce_audio_formats/codecs/flac/libFLAC/stream_encoder.c"
#include "juce_audio_formats/codecs/flac/libFLAC/stream_encoder_intrin_avx2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/stream_encoder_intrin_sse2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/stream_encoder_intrin_ssse3.c"
#include "juce_audio_formats/codecs/flac/libFLAC/fixed_intrin_avx2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/fixed_intrin_sse2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/fixed_intrin_sse42.c"
#include "juce_audio_formats/codecs/flac/libFLAC/fixed_intrin_ssse3.c"
