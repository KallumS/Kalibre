// zlib, Kalibre's own copy (decision 0199, layer 6, piece 4; docs/framework/zip.md): the
// zlib 1.3.2 JUCE 9.0.5 carries (zlib's own licence), fetched with JUCE so nothing more
// is downloaded, built as JUCE builds it (juce_core_zlib.c: the same files, in the same
// order) so it squeezes to the same bytes. Every name zlib links by gets "z_" in front
// (zlib's own Z_PREFIX, KfZlibSettings.h, which Source/Framework/Zip.cpp uses too), so this
// copy and JUCE's (whose names are zlib's plain ones) can be in one program until JUCE's
// is gone. The same copy on the Mac, Windows and Linux.
#include "KfZlibSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "juce_core/zip/zlib/adler32.c"
#include "juce_core/zip/zlib/compress.c"
#include "juce_core/zip/zlib/crc32.c"
#include "juce_core/zip/zlib/deflate.c"
#include "juce_core/zip/zlib/inffast.c"
#undef GZIP
#include "juce_core/zip/zlib/inflate.c"
#include "juce_core/zip/zlib/inftrees.c"
#include "juce_core/zip/zlib/trees.c"
#include "juce_core/zip/zlib/zutil.c"
