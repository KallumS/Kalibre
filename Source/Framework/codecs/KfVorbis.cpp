// libvorbis, Kalibre's own copy (CodecSettings.h says how and why): every
// file JUCE builds, the encoder too, as one piece of code needs the next.
// As JUCE does, it's built as C++ inside a namespace of its own (JUCE's
// copy changes vorbisfile.c into C++), so its names are kf::vorbis's and
// can't meet JUCE's; libogg, which it calls, is Kalibre's C copy (KfOgg.c).
#include "CodecSettings.h"

#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

extern "C"
{
 #include "juce_audio_formats/codecs/ogg/include/ogg/ogg.h"
}

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
 #pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined (_MSC_VER)
 #pragma warning (disable: 4267 4127 4244 4100 4701 4702 4013 4133 4206 4305 4189 4706 4995 4365 4456 4457 4459 6297 6011 6001 6308 6255 6386 6385 6246 6387 6263 6262 28182)
#endif

namespace kf::vorbis
{
#include "juce_audio_formats/codecs/vorbis/include/vorbis/vorbisenc.h"
#include "juce_audio_formats/codecs/vorbis/include/vorbis/codec.h"
#include "juce_audio_formats/codecs/vorbis/include/vorbis/vorbisfile.h"

#include "juce_audio_formats/codecs/vorbis/lib/analysis.c"
#include "juce_audio_formats/codecs/vorbis/lib/bitrate.c"
#include "juce_audio_formats/codecs/vorbis/lib/block.c"
#include "juce_audio_formats/codecs/vorbis/lib/codebook.c"
#include "juce_audio_formats/codecs/vorbis/lib/envelope.c"
#include "juce_audio_formats/codecs/vorbis/lib/floor0.c"
#include "juce_audio_formats/codecs/vorbis/lib/floor1.c"
#include "juce_audio_formats/codecs/vorbis/lib/info.c"
#include "juce_audio_formats/codecs/vorbis/lib/lpc.c"
#include "juce_audio_formats/codecs/vorbis/lib/lsp.c"
#include "juce_audio_formats/codecs/vorbis/lib/mapping0.c"
#include "juce_audio_formats/codecs/vorbis/lib/mdct.c"
#include "juce_audio_formats/codecs/vorbis/lib/psy.c"
#include "juce_audio_formats/codecs/vorbis/lib/registry.c"
#include "juce_audio_formats/codecs/vorbis/lib/res0.c"
#include "juce_audio_formats/codecs/vorbis/lib/sharedbook.c"
#include "juce_audio_formats/codecs/vorbis/lib/smallft.c"
#include "juce_audio_formats/codecs/vorbis/lib/synthesis.c"
#include "juce_audio_formats/codecs/vorbis/lib/vorbisenc.c"
#include "juce_audio_formats/codecs/vorbis/lib/vorbisfile.c"
#include "juce_audio_formats/codecs/vorbis/lib/window.c"
} // namespace kf::vorbis
