// How Kalibre's own copy of libopus, opusfile and libopusenc is built (decision 0195,
// layer 5): their makers' releases (libopus 1.6.1, opusfile 0.12+, libopusenc 0.3, BSD
// licensed, UPSTREAM.txt beside each), kept in ThirdParty/codecs/opus since 0199 layer 7,
// each file built on its own (cmake/App.cmake) with these settings read first: the
// floating-point build, and the processor's own instructions taken as there. Every global
// name gets "kf_" in front (CodecNames.h, through CodecSettings.h).
#pragma once

#include "CodecSettings.h"
#undef PACKAGE_VERSION   // FLAC's; libopus sets its own (package_version.h)

// The standard floating-point build of libopus; the SIMD every processor of
// the kind has (NEON on 64-bit Arm, SSE and SSE2 on 64-bit Intel) presumed.
#define OPUS_BUILD 1
#define USE_ALLOCA 1
#define OPUS_WILL_BE_SLOW 1   // quiets GCC's warning in a Debug build that it will be
#if defined (__FAST_MATH__) && ! defined (FLOAT_APPROX)
 #define FLOAT_APPROX 1
#endif
#if ! defined (_MSC_VER)
 #define HAVE_LRINT 1
 #define HAVE_LRINTF 1
#endif
#if defined (__aarch64__) || defined (_M_ARM64)          // 64-bit Arm: NEON always there
 #define OPUS_ARM_MAY_HAVE_NEON_INTR 1
 #define OPUS_ARM_PRESUME_NEON_INTR 1
#endif
#if defined (__x86_64__) || defined (_M_X64)             // 64-bit Intel and AMD: SSE2 always there
 #define OPUS_X86_MAY_HAVE_SSE 1
 #define OPUS_X86_PRESUME_SSE 1
 #define OPUS_X86_MAY_HAVE_SSE2 1
 #define OPUS_X86_PRESUME_SSE2 1
#endif
