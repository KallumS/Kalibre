// How Kalibre's own copy of libopus and opusfile is built (decision 0195,
// layer 5): the sources JUCE 9.0.5 carried (libopus 1.6.1, opusfile 0.12+,
// BSD licensed, JUCE_UPSTREAM.txt beside them), kept in ThirdParty/codecs/opus
// since 0199 layer 7; with the settings JUCE builds them with
// (juce_opus_config.h), written out here without JUCE's headers, so they
// decode exactly as JUCE's copy does. Every global name gets "kf_" in front
// (CodecNames.h, through CodecSettings.h).
#pragma once

#include "CodecSettings.h"
#undef PACKAGE_VERSION   // FLAC's; libopus sets its own (package_version.h)

// The standard floating-point build of libopus; the SIMD every processor of
// the kind has (NEON on 64-bit Arm, SSE and SSE2 on 64-bit Intel) presumed.
#define OPUS_BUILD 1
#define USE_ALLOCA 1
#if defined (__FAST_MATH__) && ! defined (FLOAT_APPROX)
 #define FLOAT_APPROX 1
#endif
#if ! defined (_MSC_VER)
 #define HAVE_LRINT 1
 #define HAVE_LRINTF 1
#endif
#if defined (__aarch64__) || defined (_M_ARM64)          // JUCE_ARM && JUCE_64BIT
 #define OPUS_ARM_MAY_HAVE_NEON_INTR 1
 #define OPUS_ARM_PRESUME_NEON_INTR 1
#endif
#if defined (__x86_64__) || defined (_M_X64)             // JUCE_INTEL && JUCE_64BIT
 #define OPUS_X86_MAY_HAVE_SSE 1
 #define OPUS_X86_PRESUME_SSE 1
 #define OPUS_X86_MAY_HAVE_SSE2 1
 #define OPUS_X86_PRESUME_SSE2 1
#endif
