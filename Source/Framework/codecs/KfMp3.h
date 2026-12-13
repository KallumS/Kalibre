/*
    minimp3 (CC0, github.com/lieff/minimp3, the commit cmake/App.cmake names)
    for kf::audio's MP3 reader (decision 0195, layer 5): floats out, its two
    global names made "kf_..." so no other copy in the program can clash.
*/

#pragma once

#define mp3dec_init kf_mp3dec_init
#define mp3dec_decode_frame kf_mp3dec_decode_frame
#define mp3dec_f32_to_s16 kf_mp3dec_f32_to_s16
#define MINIMP3_FLOAT_OUTPUT
#include "minimp3.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One frame Kalibre has found itself (as JUCE's MP3 reader finds them),
   decoded by minimp3 without its own search for frames: frame is the frame,
   header first, frameBytes long; for layer 3, dec->reserv_buf holds the bit
   reservoir it reaches back into (dec->reserv bytes). pcm gets the samples,
   interleaved, room for MINIMP3_MAX_SAMPLES_PER_FRAME. Returns the samples
   per channel made: 0 when minimp3 couldn't decode it. juceGivesUp is set
   when JUCE's decoder would stop part way through the frame (its bits run
   past what a granule may hold, only in damaged data); then only the
   granules before are made, as JUCE makes them. tails holds each
   channel's windowed overlap, 2 x 576 floats, zeroed where the decoder is
   (in place of minimp3's own, which can't follow block types in any order). */
int kf_mp3_decode_known_frame (mp3dec_t* dec, float* tails, const unsigned char* frame, int frameBytes, float* pcm, int* juceGivesUp);

#ifdef __cplusplus
}
#endif
