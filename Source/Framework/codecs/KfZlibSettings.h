// How Kalibre's own zlib is built and called (KfZlib.c, Source/Framework/Zip.cpp): zlib's
// own prefix on every name it links by, and the settings JUCE's juce_zlib.h gives it.
#pragma once

#ifndef Z_PREFIX
 #define Z_PREFIX 1
#endif
#ifndef ZLIB_CONST
 #define ZLIB_CONST 1
#endif
#ifndef HAVE_MEMCPY
 #define HAVE_MEMCPY 1
#endif

// The one name zlib keeps that Z_PREFIX doesn't change (it begins "z_" already).
#define z_errmsg kf_z_errmsg
