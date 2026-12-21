// How Kalibre calls its copy of zlib (Source/Framework/Zip.cpp, Image.cpp): zlib's own
// prefix on every name it links by, its inputs const, memcpy used, and its one message
// table's name Kalibre's own. cmake/App.cmake builds zlib's files with the same four:
// keep them in step.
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
