/*
    How Kalibre builds LV2's libraries (lilv, serd, sord, sratom; ISC
    licensed, each with its COPYING): the settings their own build systems
    would write, as the copy JUCE 9.0.5 carried was built (0199, layer 7),
    with the compiler's own names for the system in place of JUCE's.
*/
#pragma once

#define LILV_DYN_MANIFEST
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

#define LILV_VERSION "0.24.12"
#define SERD_VERSION "0.30.10"
#define SORD_VERSION "0.16.9"
#define SRATOM_VERSION "0.6.8"

#define LILV_CXX 1

#if defined (_WIN32)
 #define LILV_DIR_SEP "\\"
 #define LILV_PATH_SEP ";"
#else
 #define LILV_DIR_SEP "/"
 #define LILV_PATH_SEP ":"
#endif

#ifndef LILV_DEFAULT_LV2_PATH
 #if defined (__APPLE__)
  #define LILV_DEFAULT_LV2_PATH \
    "~/Library/Audio/Plug-Ins/LV2"  LILV_PATH_SEP \
    "~/.lv2"                        LILV_PATH_SEP \
    "/usr/local/lib/lv2"            LILV_PATH_SEP \
    "/usr/lib/lv2"                  LILV_PATH_SEP \
    "/Library/Audio/Plug-Ins/LV2"
 #elif defined (_WIN32)
  #define LILV_DEFAULT_LV2_PATH \
    "%APPDATA%\\LV2"                LILV_PATH_SEP \
    "%COMMONPROGRAMFILES%\\LV2"
 #else
  #define LILV_DEFAULT_LV2_PATH \
    "~/.lv2"                        LILV_PATH_SEP \
    "/usr/lib/lv2"                  LILV_PATH_SEP \
    "/usr/local/lib/lv2"
 #endif
#endif
