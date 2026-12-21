// FLAC's decoder and what it shares with the encoder (KfFlacEncoder.c), Kalibre's own copy (CodecSettings.h says how and why).
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "FLAC/all.h"
#include "flac/src/libFLAC/bitmath.c"
#include "flac/src/libFLAC/bitreader.c"
#include "flac/src/libFLAC/bitwriter.c"
#include "flac/src/libFLAC/cpu.c"
#include "flac/src/libFLAC/crc.c"
#include "flac/src/libFLAC/fixed.c"
#include "flac/src/libFLAC/float.c"
#include "flac/src/libFLAC/format.c"
#include "flac/src/libFLAC/lpc.c"
#include "flac/src/libFLAC/lpc_intrin_avx2.c"
#include "flac/src/libFLAC/lpc_intrin_fma.c"
#include "flac/src/libFLAC/lpc_intrin_neon.c"
#include "flac/src/libFLAC/lpc_intrin_sse2.c"
#include "flac/src/libFLAC/lpc_intrin_sse41.c"
#include "flac/src/libFLAC/md5.c"
#include "flac/src/libFLAC/memory.c"
#include "flac/src/libFLAC/stream_decoder.c"
#include "flac/src/libFLAC/stream_encoder_framing.c"
#include "flac/src/libFLAC/window.c"
#ifdef _WIN32
 #include "flac/src/share/win_utf8_io/win_utf8_io.c"
#endif
