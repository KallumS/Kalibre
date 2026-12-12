// How Kalibre's own copy of FLAC, libogg and libvorbis is built (decision
// 0195, layer 4): the sources JUCE 9.0.5 carries (FLAC 1.5.0, libogg 1.3.6,
// libvorbis 1.3.7, all BSD licensed), fetched with JUCE, so nothing more is
// downloaded; with the settings JUCE builds them with
// (juce_flac_config.h, juce_OggVorbisAudioFormat.cpp), so they decode
// exactly as JUCE's copy does. Every global name gets "kf_" in front
// (CodecNames.h), so this copy and JUCE's can be in one program until
// JUCE's is gone (layer 6).
#pragma once

#ifndef KF_CODEC_NAMES_OFF   // tools/codec_names.py builds without, to list the names
 #include "CodecNames.h"
#endif

#if defined (_MSC_VER)
 #define JUCE_MSVC 1
 #define JUCE_CDECL __cdecl
#else
 #define JUCE_CDECL
#endif

#if defined (__APPLE__) && ! defined (__MACOSX__)
 #define __MACOSX__ 1
#endif

// FLAC, as juce_flac_config.h sets it.
#define PACKAGE_VERSION "1.5.0"
#define FLAC__NO_DLL 1
#define FLAC__HAS_OGG 0
#if ! defined (_MSC_VER)
 #define HAVE_LROUND 1
#endif
#if defined (__APPLE__)
 #define FLAC__SYS_DARWIN 1
#endif
#if defined (__x86_64__) || defined (_M_X64)
 #define FLAC__CPU_X86_64 1
 #define FLAC__HAS_X86INTRIN 1
#elif defined (__i386__) || defined (_M_IX86)
 #define FLAC__CPU_IA32 1
 #define FLAC__HAS_X86INTRIN 1
#endif
#if defined (__aarch64__) || defined (_M_ARM64)
 #define FLAC__CPU_ARM64 1
 #if defined (__ARM_NEON__) || defined (__ARM_NEON) || defined (_M_ARM64)   // JUCE_USE_ARM_NEON
  #define FLAC__HAS_NEONINTRIN 1
  #define FLAC__HAS_A64NEONINTRIN 1
 #endif
#endif
#undef DEBUG    // some FLAC code prints if this is defined
#ifndef NDEBUG
 #define NDEBUG // and some prints the processor's details unless this is
#endif
