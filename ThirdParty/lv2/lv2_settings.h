/*
    How Kalibre builds LV2's libraries (lilv, serd, sord, sratom and zix; ISC
    licensed, each with its COPYING): built in, not as DLLs, each library's
    own src/*_config.h detecting the system as their own builds do when
    nothing is set (0199 layer 7; updated from the copies JUCE 9.0.5 carried
    on 21 December 2026). The rest of their build's settings are in
    cmake/App.cmake (KalibreLv2Libs, KalibreZix).
*/
#pragma once

#define LV2_STATIC
// Also given by the build (cmake/App.cmake), to every file that includes their headers.
#ifndef LILV_STATIC
 #define LILV_STATIC
#endif
#ifndef SERD_STATIC
 #define SERD_STATIC
#endif
#ifndef SORD_STATIC
 #define SORD_STATIC
#endif
#ifndef SRATOM_STATIC
 #define SRATOM_STATIC
#endif
#ifndef ZIX_STATIC
 #define ZIX_STATIC
#endif

// What separates folders in LV2_PATH, as lilv reads it (its src/lilv_config.h), for
// Kalibre's LV2 hosting (Source/Engine/Lv2Host.cpp).
#ifndef LILV_PATH_SEP
 #if defined (_WIN32)
  #define LILV_PATH_SEP ";"
 #else
  #define LILV_PATH_SEP ":"
 #endif
#endif
