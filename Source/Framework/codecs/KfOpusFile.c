// opusfile, Kalibre's own copy (OpusSettings.h says how and why): the files
// JUCE builds to read Opus (juce_audio_formats_opusfile.c), and libopusenc,
// its writer, after them in the same file as JUCE builds it (0199 layer 7,
// piece 8, step d: kf::audio::Writer::opus). It reads its pages with
// Kalibre's libogg (KfOgg.c).
#include "OpusSettings.h"

#if defined (__clang__) || defined (__GNUC__)   // not Kalibre's code: its warnings are upstream's (the build adds -w)
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif

#include "opus/opusfile/src/info.c"
#include "opus/opusfile/src/internal.c"
#include "opus/opusfile/src/opusfile.c"
#include "opus/opusfile/src/stream.c"
#include "opus/opusfile/src/http.c"

// libopusenc, as juce_audio_formats_opusfile.c builds it after opusfile.
#include "opus/libopusenc/package_version.h"
// libopusenc's bundled speex resampler
#define OUTSIDE_SPEEX 1
#define RANDOM_PREFIX libopusenc
// ogg_packer.c is a mini-fork of libogg's page writer: its static
// ogg_page_checksum_set conflicts with the declaration in ogg.h, and its
// shift_buffer with the one in opusenc.c
#define ogg_page_checksum_set libopusenc_ogg_page_checksum_set
#define shift_buffer libopusenc_shift_buffer
#include "opus/libopusenc/src/ogg_packer.c"
#undef ogg_page_checksum_set
#undef shift_buffer
#include "opus/libopusenc/src/opus_header.c"
#include "opus/libopusenc/src/opusenc.c"
#include "opus/libopusenc/src/picture.c"
#include "opus/libopusenc/src/resample.c"
#include "opus/libopusenc/src/unicode_support.c"
