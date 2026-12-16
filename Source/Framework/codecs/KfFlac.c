// FLAC's decoder and what it shares with the encoder (KfFlacEncoder.c), Kalibre's own copy (CodecSettings.h says how and why).
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "flac/all.h"
#include "flac/libFLAC/bitmath.c"
#include "flac/libFLAC/bitreader.c"
#include "flac/libFLAC/bitwriter.c"
#include "flac/libFLAC/cpu.c"
#include "flac/libFLAC/crc.c"
#include "flac/libFLAC/fixed.c"
#include "flac/libFLAC/float.c"
#include "flac/libFLAC/format.c"
#include "flac/libFLAC/lpc_flac.c"
#include "flac/libFLAC/lpc_intrin_avx2.c"
#include "flac/libFLAC/lpc_intrin_fma.c"
#include "flac/libFLAC/lpc_intrin_neon.c"
#include "flac/libFLAC/lpc_intrin_sse2.c"
#include "flac/libFLAC/lpc_intrin_sse41.c"
#include "flac/libFLAC/md5.c"
#include "flac/libFLAC/memory.c"
#include "flac/libFLAC/stream_decoder.c"
#include "flac/libFLAC/stream_encoder_framing.c"
#include "flac/libFLAC/window_flac.c"
#ifdef _WIN32
 #include "flac/win_utf8_io/win_utf8_io.c"
#endif
