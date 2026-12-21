// libogg, Kalibre's own copy (CodecSettings.h says how and why).
#include "CodecSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "ogg/src/bitwise.c"
#include "ogg/src/framing.c"
