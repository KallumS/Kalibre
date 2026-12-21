// FLAC's encoder, Kalibre's own copy (CodecSettings.h says how and why), for
// writing FLAC (0195, layer 6): the encoder's files and the processor-specific
// ones it calls. Windows' UTF-8 helpers are already in KfFlac.c.
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "flac/src/libFLAC/stream_encoder.c"
#include "flac/src/libFLAC/stream_encoder_intrin_avx2.c"
#include "flac/src/libFLAC/stream_encoder_intrin_sse2.c"
#include "flac/src/libFLAC/stream_encoder_intrin_ssse3.c"
#include "flac/src/libFLAC/fixed_intrin_avx2.c"
#include "flac/src/libFLAC/fixed_intrin_sse2.c"
#include "flac/src/libFLAC/fixed_intrin_sse42.c"
#include "flac/src/libFLAC/fixed_intrin_ssse3.c"
