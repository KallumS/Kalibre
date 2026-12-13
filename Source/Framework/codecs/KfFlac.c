// FLAC's decoder and what it shares with the encoder (KfFlacEncoder.c), Kalibre's own copy (CodecSettings.h says how and why).
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "juce_audio_formats/codecs/flac/all.h"
#include "juce_audio_formats/codecs/flac/libFLAC/bitmath.c"
#include "juce_audio_formats/codecs/flac/libFLAC/bitreader.c"
#include "juce_audio_formats/codecs/flac/libFLAC/bitwriter.c"
#include "juce_audio_formats/codecs/flac/libFLAC/cpu.c"
#include "juce_audio_formats/codecs/flac/libFLAC/crc.c"
#include "juce_audio_formats/codecs/flac/libFLAC/fixed.c"
#include "juce_audio_formats/codecs/flac/libFLAC/float.c"
#include "juce_audio_formats/codecs/flac/libFLAC/format.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_flac.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_intrin_avx2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_intrin_fma.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_intrin_neon.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_intrin_sse2.c"
#include "juce_audio_formats/codecs/flac/libFLAC/lpc_intrin_sse41.c"
#include "juce_audio_formats/codecs/flac/libFLAC/md5.c"
#include "juce_audio_formats/codecs/flac/libFLAC/memory.c"
#include "juce_audio_formats/codecs/flac/libFLAC/stream_decoder.c"
#include "juce_audio_formats/codecs/flac/libFLAC/stream_encoder_framing.c"
#include "juce_audio_formats/codecs/flac/libFLAC/window_flac.c"
#ifdef _WIN32
 #include "juce_audio_formats/codecs/flac/win_utf8_io/win_utf8_io.c"
#endif
