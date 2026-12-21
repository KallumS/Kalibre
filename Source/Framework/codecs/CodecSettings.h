// How Kalibre's own copy of FLAC, libogg and libvorbis is built (decision
// 0195, layer 4): FLAC 1.5.0, libogg 1.3.6 and libvorbis 1.3.7 as released
// (all BSD licensed, in ThirdParty/codecs; Vorbis with two changes of
// Kalibre's own, its UPSTREAM.txt says which), set as below, so they decode
// exactly as Kalibre's kept answers have it. Every global name gets "kf_" in
// front (CodecNames.h), so no other copy in the program can meet them.
// Every one of their files is built with this first (KfFlac.c and the rest,
// and cmake/App.cmake's one file for each of Vorbis's).
#pragma once

#ifndef KF_CODEC_NAMES_OFF   // tools/codec_names.py builds without, to list the names
 #include "CodecNames.h"
#endif

#if defined (__APPLE__) && ! defined (__MACOSX__)
 #define __MACOSX__ 1
#endif

// FLAC: no library to export from, no Ogg FLAC, and each processor's own code.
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
 #if defined (__ARM_NEON__) || defined (__ARM_NEON) || defined (_M_ARM64)   // the processor has NEON
  #define FLAC__HAS_NEONINTRIN 1
  #define FLAC__HAS_A64NEONINTRIN 1
 #endif
#endif
#undef DEBUG    // some FLAC code prints if this is defined
#ifndef NDEBUG
 #define NDEBUG // and some prints the processor's details unless this is
#endif

// libvorbis: its default rounding on every system (Kalibre's change in its os.h).
#define KF_VORBIS_PLAIN_ROUNDING 1
