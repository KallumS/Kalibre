# The app: the CLAP SDK (hosting CLAP, decision 0021), Signalsmith Stretch
# (spectral warping, decision 0022), the ARA SDK on the Mac and Windows, and the
# other libraries below. All fetched at fixed versions. To use copies already on
# disk, pass -DFETCHCONTENT_SOURCE_DIR_CLAP=... (and _SIGNALSMITH_STRETCH,
# _SIGNALSMITH_LINEAR, _ARA_SDK and the rest). No JUCE since 0199's layer 7,
# piece 9: what its download carried that Kalibre uses is in ThirdParty/.

include(FetchContent)

# How Kalibre's programs are compiled (0201, step 11; first 0199 layer 7, piece 9):
# optimised fully in Release, not at all in Debug (with its debug names), so the sums
# round as Kalibre's kept answers have them; and the checks Kalibre's own code is built
# clean against (warnings only; the libraries Kalibre keeps build with -w).
add_library(kalibre_config_flags INTERFACE)
if(MSVC)
    target_compile_options(kalibre_config_flags INTERFACE $<IF:$<CONFIG:Debug>,/Od,/Ox> /MP /EHsc)
    # Debug's symbols in the object files, unless CMake's own policy (CMP0141) sets them.
    if(POLICY CMP0141)
        cmake_policy(GET CMP0141 _kalibre_cmp0141)
    endif()
    if(NOT _kalibre_cmp0141 STREQUAL "NEW")
        target_compile_options(kalibre_config_flags INTERFACE $<$<CONFIG:Debug>:/Zi>)
    endif()
else()
    target_compile_options(kalibre_config_flags INTERFACE $<$<CONFIG:Debug>:-g -O0> $<$<CONFIG:Release>:-O3>)
endif()
# DEBUG and _DEBUG in Debug, NDEBUG and _NDEBUG in Release, on every system (Build 916's
# Linux Debug had no _DEBUG without them: KF_DEBUG 0).
target_compile_definitions(kalibre_config_flags INTERFACE $<IF:$<CONFIG:Debug>,DEBUG=1 _DEBUG=1,NDEBUG=1 _NDEBUG=1>)

add_library(kalibre_warning_flags INTERFACE)
if(MSVC)
    target_compile_options(kalibre_warning_flags INTERFACE "/W4")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(_kalibre_cxx $<OR:$<COMPILE_LANGUAGE:CXX>,$<COMPILE_LANGUAGE:OBJCXX>>)
    set(_kalibre_objc $<OR:$<COMPILE_LANGUAGE:OBJC>,$<COMPILE_LANGUAGE:OBJCXX>>)
    target_compile_options(kalibre_warning_flags INTERFACE
        -Wall -Wpedantic -Wdeprecated -Wunreachable-code -Wswitch-enum -Wfloat-equal
        # numbers turned into other numbers
        -Wconversion -Wsign-conversion -Wshorten-64-to-32 -Wint-conversion -Wconstant-conversion
        -Wbool-conversion -Wsign-compare -Wshift-sign-overflow -Wnullable-to-nonnull-conversion
        # names hidden, values not set, parts left out
        -Wshadow-all -Wuninitialized -Wconditional-uninitialized -Wmissing-field-initializers
        -Wmissing-prototypes -Wunused-parameter -Wextra-semi
        # memory read as another type
        -Wstrict-aliasing -Wcast-align
        -Wno-ignored-qualifiers
        $<${_kalibre_cxx}:-Wzero-as-null-pointer-constant -Wunused-private-field -Woverloaded-virtual
            -Wreorder -Winconsistent-missing-destructor-override>
        # Apple's calls newer than the Mac Kalibre runs on, unguarded
        $<${_kalibre_objc}:-Wunguarded-availability -Wunguarded-availability-new>)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(kalibre_warning_flags INTERFACE
        -Wall -Wextra -Wpedantic -Wunreachable-code -Wswitch-enum -Wfloat-equal -Wredundant-decls
        -Wsign-conversion -Wsign-compare
        -Wshadow -Wuninitialized -Wmissing-field-initializers -Wunused-parameter
        -Wstrict-aliasing -Wcast-align
        # GCC's that Kalibre's code doesn't keep to
        -Wno-implicit-fallthrough -Wno-maybe-uninitialized -Wno-ignored-qualifiers -Wno-multichar -Wno-strict-overflow
        $<$<COMPILE_LANGUAGE:CXX>:-Wzero-as-null-pointer-constant -Woverloaded-virtual -Wreorder>)
endif()

FetchContent_Declare(clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG        1.2.9
    GIT_SHALLOW    TRUE)

FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        1.4.0
    GIT_SHALLOW    TRUE)

# What JUCE's download carried that Kalibre uses itself is kept in ThirdParty/
# since 0199's layer 7 (the same files; ThirdParty/README.md): the codecs, zlib,
# the VST3 SDK and LV2's libraries.
set(KALIBRE_VST3_SDK ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/vst3sdk)
set(KALIBRE_LV2 ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lv2)
set(KALIBRE_LV2_INCLUDES ${KALIBRE_LV2} ${KALIBRE_LV2}/lv2 ${KALIBRE_LV2}/serd ${KALIBRE_LV2}/sord
                         ${KALIBRE_LV2}/sratom ${KALIBRE_LV2}/lilv ${KALIBRE_LV2}/zix)

# Kalibre's own copy of FLAC, libogg and libvorbis (0195, layer 4): their releases'
# files (ThirdParty/codecs, each library's UPSTREAM.txt), built as Kalibre's library with
# every global name made "kf_..." (Source/Framework/codecs/CodecNames.h,
# tools/codec_names.py). Only the app build has them (the core build fetches nothing);
# kf::audio reads FLAC and Ogg with them.
# minimp3 (CC0), a small MP3 frame decoder, downloaded with the musician's
# yes (12 December): MP3 where the system has no decoder of its own that
# JUCE uses (Linux, and Windows, where JUCE reads MP3 itself). Pinned to one
# commit; only minimp3.h, the decoder, is built (codecs/KfMp3.c).
FetchContent_Declare(minimp3
    GIT_REPOSITORY https://github.com/lieff/minimp3.git
    GIT_TAG        4d4fc5c9cf7446eab24f14dde6e322891dc82135)
FetchContent_GetProperties(minimp3)
if(NOT minimp3_POPULATED)
    FetchContent_Populate(minimp3)
endif()

# Each library's own include folders, as its own build has them: FLAC's public and private
# headers, Ogg's and Vorbis's public ones, and Ogg's config_types.h made from its own
# config_types.h.in as libogg's build makes it (the standard sized types of <stdint.h>).
set(_kalibre_codecs ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/codecs)
set(_kalibre_made_codecs ${CMAKE_CURRENT_BINARY_DIR}/kalibre-codecs)
set(INCLUDE_INTTYPES_H 0)
set(INCLUDE_STDINT_H 1)
set(INCLUDE_SYS_TYPES_H 0)
set(SIZE16 int16_t)
set(USIZE16 uint16_t)
set(SIZE32 int32_t)
set(USIZE32 uint32_t)
set(SIZE64 int64_t)
set(USIZE64 uint64_t)
configure_file(${_kalibre_codecs}/ogg/include/ogg/config_types.h.in ${_kalibre_made_codecs}/ogg/config_types.h @ONLY)
set(KALIBRE_CODEC_INCLUDES ${_kalibre_codecs}/flac/include ${_kalibre_codecs}/flac/src/libFLAC/include
    ${_kalibre_codecs}/ogg/include ${_kalibre_codecs}/vorbis/include ${_kalibre_codecs}/opus/opus/include
    ${_kalibre_codecs}/opus/opusfile/include ${_kalibre_codecs}/opus/libopusenc/include ${_kalibre_made_codecs})
# libvorbis's files, each built on its own as libvorbis's build does (they can't share one:
# two of them define the same name), each opened by a file made here that reads
# CodecSettings.h first, so its names are "kf_..." too, and then C's <tgmath.h>, so a sum
# on a float (sqrt, log, exp, pow...) is done in float, as Kalibre's copy always did it
# (it was built as C++, whose maths does so): without it, 6 of 156 Vorbis files written
# came out differently, and the made-up files read from them.
set(_kalibre_vorbis analysis bitrate block codebook envelope floor0 floor1 info lpc lsp mapping0 mdct psy
    registry res0 sharedbook smallft synthesis vorbisenc vorbisfile window)
set(_kalibre_vorbis_made)
foreach(_f IN LISTS _kalibre_vorbis)
    file(CONFIGURE OUTPUT ${_kalibre_made_codecs}/vorbis/${_f}.c CONTENT
        "// Made by cmake/App.cmake: libvorbis's ${_f}.c, with Kalibre's settings first.\n#include \"CodecSettings.h\"\n#include <tgmath.h>\n#include \"${_kalibre_codecs}/vorbis/lib/${_f}.c\"\n")
    list(APPEND _kalibre_vorbis_made ${_kalibre_made_codecs}/vorbis/${_f}.c)
endforeach()

# libopus, opusfile and libopusenc (0195 layer 5; ThirdParty/codecs/opus, as their makers
# released them): each file built on its own, as their own builds do, opened by a file made
# here that reads OpusSettings.h first (so its names are "kf_..." too) and gives what each
# library's own build gives it: libopus's and libopusenc's versions, and the Speex resampler's
# name and setting libopusenc builds it with. libopus's processor files are built only for
# their processor (an #if in each made file, so a Mac's two processors build from one list).
set(_kalibre_opus_version 1.6.1)
set(_kalibre_opusenc_version 0.3)
set(_kalibre_opus_files
    src/opus.c src/opus_decoder.c src/opus_encoder.c src/extensions.c src/opus_multistream.c
    src/opus_multistream_encoder.c src/opus_multistream_decoder.c src/repacketizer.c src/opus_projection_encoder.c src/opus_projection_decoder.c
    src/mapping_matrix.c src/analysis.c src/mlp.c src/mlp_data.c celt/bands.c
    celt/celt.c celt/celt_encoder.c celt/celt_decoder.c celt/cwrs.c celt/entcode.c
    celt/entdec.c celt/entenc.c celt/kiss_fft.c celt/laplace.c celt/mathops.c
    celt/mdct.c celt/modes.c celt/pitch.c celt/celt_lpc.c celt/quant_bands.c
    celt/rate.c celt/vq.c silk/CNG.c silk/code_signs.c silk/init_decoder.c
    silk/decode_core.c silk/decode_frame.c silk/decode_parameters.c silk/decode_indices.c silk/decode_pulses.c
    silk/decoder_set_fs.c silk/dec_API.c silk/enc_API.c silk/encode_indices.c silk/encode_pulses.c
    silk/gain_quant.c silk/interpolate.c silk/LP_variable_cutoff.c silk/NLSF_decode.c silk/NSQ.c
    silk/NSQ_del_dec.c silk/PLC.c silk/shell_coder.c silk/tables_gain.c silk/tables_LTP.c
    silk/tables_NLSF_CB_NB_MB.c silk/tables_NLSF_CB_WB.c silk/tables_other.c silk/tables_pitch_lag.c silk/tables_pulses_per_block.c
    silk/VAD.c silk/control_audio_bandwidth.c silk/quant_LTP_gains.c silk/VQ_WMat_EC.c silk/HP_variable_cutoff.c
    silk/NLSF_encode.c silk/NLSF_VQ.c silk/NLSF_unpack.c silk/NLSF_del_dec_quant.c silk/process_NLSFs.c
    silk/stereo_LR_to_MS.c silk/stereo_MS_to_LR.c silk/check_control_input.c silk/control_SNR.c silk/init_encoder.c
    silk/control_codec.c silk/A2NLSF.c silk/ana_filt_bank_1.c silk/biquad_alt.c silk/bwexpander_32.c
    silk/bwexpander.c silk/debug.c silk/decode_pitch.c silk/inner_prod_aligned.c silk/lin2log.c
    silk/log2lin.c silk/LPC_analysis_filter.c silk/LPC_inv_pred_gain.c silk/table_LSF_cos.c silk/NLSF2A.c
    silk/NLSF_stabilize.c silk/NLSF_VQ_weights_laroia.c silk/pitch_est_tables.c silk/resampler.c silk/resampler_down2_3.c
    silk/resampler_down2.c silk/resampler_private_AR2.c silk/resampler_private_down_FIR.c silk/resampler_private_IIR_FIR.c silk/resampler_private_up2_HQ.c
    silk/resampler_rom.c silk/sigm_Q15.c silk/sort.c silk/sum_sqr_shift.c silk/stereo_decode_pred.c
    silk/stereo_encode_pred.c silk/stereo_find_predictor.c silk/stereo_quant_pred.c silk/LPC_fit.c silk/float/apply_sine_window_FLP.c
    silk/float/corrMatrix_FLP.c silk/float/encode_frame_FLP.c silk/float/find_LPC_FLP.c silk/float/find_LTP_FLP.c silk/float/find_pitch_lags_FLP.c
    silk/float/find_pred_coefs_FLP.c silk/float/LPC_analysis_filter_FLP.c silk/float/LTP_analysis_filter_FLP.c silk/float/LTP_scale_ctrl_FLP.c silk/float/noise_shape_analysis_FLP.c
    silk/float/process_gains_FLP.c silk/float/regularize_correlations_FLP.c silk/float/residual_energy_FLP.c silk/float/warped_autocorrelation_FLP.c silk/float/wrappers_FLP.c
    silk/float/autocorrelation_FLP.c silk/float/burg_modified_FLP.c silk/float/bwexpander_FLP.c silk/float/energy_FLP.c silk/float/inner_product_FLP.c
    silk/float/k2a_FLP.c silk/float/LPC_inv_pred_gain_FLP.c silk/float/pitch_analysis_core_FLP.c silk/float/scale_copy_vector_FLP.c silk/float/scale_vector_FLP.c
    silk/float/schur_FLP.c silk/float/sort_FLP.c)
set(_kalibre_opus_neon
    celt/arm/celt_neon_intr.c celt/arm/pitch_neon_intr.c silk/arm/biquad_alt_neon_intr.c
    silk/arm/LPC_inv_pred_gain_neon_intr.c silk/arm/NSQ_del_dec_neon_intr.c silk/arm/NSQ_neon.c)
set(_kalibre_opus_sse
    celt/x86/pitch_sse.c celt/x86/pitch_sse2.c celt/x86/vq_sse2.c)
set(_kalibre_opusfile_files info internal opusfile stream http)
set(_kalibre_opusenc_files ogg_packer opus_header opusenc picture resample unicode_support)
set(_kalibre_opus_made)
foreach(_f IN LISTS _kalibre_opus_files _kalibre_opus_neon _kalibre_opus_sse)
    set(_if "")
    set(_end "")
    if(_f IN_LIST _kalibre_opus_neon)
        set(_if "#if OPUS_ARM_PRESUME_NEON_INTR\n")
        set(_end "#endif\n")
    elseif(_f IN_LIST _kalibre_opus_sse)
        set(_if "#if OPUS_X86_PRESUME_SSE2\n")
        set(_end "#endif\n")
    endif()
    string(REPLACE "/" "-" _name ${_f})
    file(CONFIGURE OUTPUT ${_kalibre_made_codecs}/opus/${_name} CONTENT
        "// Made by cmake/App.cmake: libopus's ${_f}, with Kalibre's settings first.\n#include \"OpusSettings.h\"\n#define PACKAGE_VERSION \"${_kalibre_opus_version}\"\n${_if}#include \"${_kalibre_codecs}/opus/opus/${_f}\"\n${_end}")
    list(APPEND _kalibre_opus_made ${_kalibre_made_codecs}/opus/${_name})
endforeach()
set(_kalibre_opusfile_made)
foreach(_f IN LISTS _kalibre_opusfile_files)
    file(CONFIGURE OUTPUT ${_kalibre_made_codecs}/opusfile/${_f}.c CONTENT
        "// Made by cmake/App.cmake: opusfile's src/${_f}.c, with Kalibre's settings first.\n#include \"OpusSettings.h\"\n#include \"${_kalibre_codecs}/opus/opusfile/src/${_f}.c\"\n")
    list(APPEND _kalibre_opusfile_made ${_kalibre_made_codecs}/opusfile/${_f}.c)
endforeach()
set(_kalibre_opusenc_made)
foreach(_f IN LISTS _kalibre_opusenc_files)
    file(CONFIGURE OUTPUT ${_kalibre_made_codecs}/opusenc/${_f}.c CONTENT
        "// Made by cmake/App.cmake: libopusenc's src/${_f}.c, with Kalibre's settings first.\n#include \"OpusSettings.h\"\n#define PACKAGE_NAME \"libopusenc\"\n#define PACKAGE_VERSION \"${_kalibre_opusenc_version}\"\n#define RANDOM_PREFIX libopusenc\n#define OUTSIDE_SPEEX 1\n#include \"${_kalibre_codecs}/opus/libopusenc/src/${_f}.c\"\n")
    list(APPEND _kalibre_opusenc_made ${_kalibre_made_codecs}/opusenc/${_f}.c)
endforeach()

add_library(KalibreCodecs STATIC
    Source/Framework/codecs/KfFlac.c
    Source/Framework/codecs/KfFlacEncoder.c
    Source/Framework/codecs/KfOgg.c
    Source/Framework/codecs/KfMp3.c)
# zlib (ThirdParty/zlib, zlib's own licence, unchanged): its files built one at a time, as
# zlib's own build does, with the settings Zip.cpp and Image.cpp read from
# codecs/KfZlibSettings.h (the same four: keep them in step): every name it links by "z_..."
# (zlib's own Z_PREFIX), and its one message table's name Kalibre's own.
set(KALIBRE_ZLIB_FILES adler32 compress crc32 deflate inffast inflate inftrees trees zutil)
list(TRANSFORM KALIBRE_ZLIB_FILES PREPEND ThirdParty/zlib/)
list(TRANSFORM KALIBRE_ZLIB_FILES APPEND .c)
target_sources(KalibreCodecs PRIVATE ${KALIBRE_ZLIB_FILES})
set_source_files_properties(${KALIBRE_ZLIB_FILES} PROPERTIES
    COMPILE_DEFINITIONS "Z_PREFIX=1;ZLIB_CONST=1;HAVE_MEMCPY=1;z_errmsg=kf_z_errmsg")
target_sources(KalibreCodecs PRIVATE ${_kalibre_vorbis_made})
target_sources(KalibreCodecs PRIVATE ${_kalibre_opus_made} ${_kalibre_opusfile_made} ${_kalibre_opusenc_made})
# Each library's own folders, as its own build has them: libopus's top folder (some of its
# headers name others from there), celt, silk and silk/float (the floating-point build).
set_source_files_properties(${_kalibre_opus_made} PROPERTIES INCLUDE_DIRECTORIES
    "${_kalibre_codecs}/opus/opus;${_kalibre_codecs}/opus/opus/celt;${_kalibre_codecs}/opus/opus/silk;${_kalibre_codecs}/opus/opus/silk/float")
# Its lib folder too, as libvorbis's build has it (modes/setup_44.h reads "modes/floor_all.h").
set_source_files_properties(${_kalibre_vorbis_made} PROPERTIES INCLUDE_DIRECTORIES ${_kalibre_codecs}/vorbis/lib
    COMPILE_OPTIONS $<$<C_COMPILER_ID:MSVC>:/std:c11>)   # MSVC has <tgmath.h> from C11 only
target_include_directories(KalibreCodecs PRIVATE Source/Framework/codecs ThirdParty/codecs ThirdParty ${minimp3_SOURCE_DIR}
    ${KALIBRE_CODEC_INCLUDES})
target_compile_features(KalibreCodecs PRIVATE cxx_std_20)
set_target_properties(KalibreCodecs PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(KalibreCodecs PRIVATE /W0)
else()
    target_compile_options(KalibreCodecs PRIVATE -w)
endif()
target_sources(KalibreFramework PRIVATE Source/Framework/AudioCodecs.cpp Source/Framework/AudioMp3.cpp)
set_source_files_properties(Source/Framework/AudioCodecs.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Framework/codecs;${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/codecs;${KALIBRE_CODEC_INCLUDES}")
set_source_files_properties(Source/Framework/AudioMp3.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Framework/codecs;${minimp3_SOURCE_DIR}")
# Zip files and zlib (0199, layer 6, piece 4): on Kalibre's copy of zlib (ThirdParty/zlib,
# built above, its names "z_..."), the same on all three systems.
target_sources(KalibreFramework PRIVATE Source/Framework/Zip.cpp Source/Framework/Image.cpp)
# PNG pictures (kf::draw::Image, 0199 layer 7, piece 6, step 7) on the same zlib.
set_source_files_properties(Source/Framework/Zip.cpp Source/Framework/Image.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Framework/codecs;${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty")
target_compile_definitions(KalibreFramework PUBLIC KF_AUDIO_CODECS=1)
target_link_libraries(KalibreFramework PUBLIC KalibreCodecs)

# Only the headers of these are wanted, not their own targets and tests.
FetchContent_GetProperties(clap)
if(NOT clap_POPULATED)
    FetchContent_Populate(clap)
endif()
FetchContent_MakeAvailable(signalsmith_stretch)

# Ableton Link (GPL v2 or later, decision 0034), headers and its asio.
FetchContent_Declare(link
    GIT_REPOSITORY https://github.com/Ableton/link.git
    GIT_TAG        Link-4.1.1
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES modules/asio-standalone)
FetchContent_GetProperties(link)
if(NOT link_POPULATED)
    FetchContent_Populate(link)
endif()
include(${link_SOURCE_DIR}/AbletonLinkConfig.cmake)
# Link's config sets C++17 for everything after it; Kalibre is C++20.
set(CMAKE_CXX_STANDARD 20)

# ysfx (Apache-2.0): the JSFX engine (REAPER's EEL2) with its graphics, for the
# family's JSFX built in as devices (decision 0066). Its engine only: not its
# own plug-in, tests or tools (its graphics view is JUCE's: Kalibre draws a JSFX
# itself, kal::JsfxView).
FetchContent_Declare(ysfx
    GIT_REPOSITORY https://github.com/JoepVanlier/ysfx.git
    GIT_TAG        5c3452fee62583aa3d1b7e877d0c758c4024af89
    GIT_SUBMODULES thirdparty/dr_libs)
FetchContent_GetProperties(ysfx)
if(NOT ysfx_POPULATED)
    FetchContent_Populate(ysfx)
endif()
# One correction (decision 0093): in @serialize, file_avail says how many values
# are left to read, as REAPER's does; ysfx said only 1 or 0, so a JSFX checking
# for at least so many (Midular) never read its saved phrase back.
set(YSFX_FILE_API ${ysfx_SOURCE_DIR}/sources/ysfx_api_file.cpp)
file(READ ${YSFX_FILE_API} ysfx_file_api)
string(REPLACE "return (m_buffer->size() > m_pos) ? 1 : 0;"
               "return (m_buffer->size() > m_pos) ? (int32_t) ((m_buffer->size() - m_pos) / 4) : 0;"
               ysfx_file_api_fixed "${ysfx_file_api}")
if(NOT ysfx_file_api_fixed STREQUAL ysfx_file_api)
    file(WRITE ${YSFX_FILE_API} "${ysfx_file_api_fixed}")
endif()
# A second (decision 0094): export_buffer_to_project, a stub in ysfx, hands the
# buffer to Kalibre (Transient Shuffler's Print), through a hook Kalibre sets.
set(YSFX_HOST_API ${ysfx_SOURCE_DIR}/sources/ysfx_api_host_interaction_dummy.hpp)
file(READ ${YSFX_HOST_API} ysfx_host_api)
string(REPLACE "static EEL_F NSEEL_CGEN_CALL export_buffer_to_project(void *, INT_PTR, EEL_F **)
{
    return 0;
}"
"extern \"C\" int (*kalibre_export_buffer_to_project) (void* fx, const double* interleaved, long long frames, int channels, double rate, int track);
int (*kalibre_export_buffer_to_project) (void*, const double*, long long, int, double, int) = nullptr;
static EEL_F NSEEL_CGEN_CALL export_buffer_to_project(void *opaque, INT_PTR np, EEL_F **parms)
{
    if (! kalibre_export_buffer_to_project || np < 4) return 0;
    ysfx_t *fx = (ysfx_t *)opaque;
    const int64_t addr = ysfx_eel_round<int64_t>(*parms[0]);
    const int64_t frames = ysfx_eel_round<int64_t>(*parms[1]);
    const int32_t channels = ysfx_eel_round<int32_t>(*parms[2]);
    if (frames <= 0 || channels <= 0 || frames * channels > 64 * 1024 * 1024) return 0;
    std::vector<double> data ((size_t) (frames * channels));
    ysfx_eel_ram_reader reader (fx->vm.get(), addr);
    for (auto &v : data) v = reader.read_next();
    return kalibre_export_buffer_to_project (fx, data.data(), frames, channels, *parms[3], np > 4 ? ysfx_eel_round<int32_t>(*parms[4]) : -1);
}"
       ysfx_host_api_fixed "${ysfx_host_api}")
# A third (decision 0153): get_host_placement, 0 for every effect in ysfx, asks Kalibre
# which track the effect is on and where in its chain. Legato Creator's two halves
# find each other by it, in the shared memory, as they do in REAPER.
string(REPLACE "static EEL_F NSEEL_CGEN_CALL get_host_placement(void *, INT_PTR, EEL_F **)
{
    return 0;
}"
"extern \"C\" double (*kalibre_get_host_placement) (void* fx, double* chain, double* flags);
double (*kalibre_get_host_placement) (void*, double*, double*) = nullptr;
static EEL_F NSEEL_CGEN_CALL get_host_placement(void *opaque, INT_PTR np, EEL_F **parms)
{
    if (! kalibre_get_host_placement) return 0;
    double chain = 0, flags = 0;
    const double track = kalibre_get_host_placement (opaque, &chain, &flags);
    if (np > 0) *parms[0] = chain;
    if (np > 1) *parms[1] = flags;
    return track;
}"
       ysfx_host_api_fixed "${ysfx_host_api_fixed}")
if(NOT ysfx_host_api_fixed STREQUAL ysfx_host_api)
    file(WRITE ${YSFX_HOST_API} "${ysfx_host_api_fixed}")
endif()
# Two for the keys (decision 0251), as REAPER gives them (WDL's own eel_lice.h, in ysfx's
# thirdparty). In ysfx_api_gfx.cpp: a named key is its letters as EEL2 writes them ('left',
# 'del', 'f1'), which ysfx packed backwards; a letter with Command (Ctrl on Windows and
# Linux) is 1 to 26, which ysfx gave as with Alt too, 257 to 282; and a script that has
# called gfx_getchar is remembered. In ysfx.cpp: mouse_cap tells such a script Command,
# Shift and the rest with no button down too, while its window has the keys.
function(kalibre_correct_ysfx file)   # then pairs: what's there, what it becomes
    file(READ ${file} was)
    set(now "${was}")
    math(EXPR last "${ARGC} - 1")
    foreach(at RANGE 1 ${last} 2)
        math(EXPR next "${at} + 1")
        string(FIND "${now}" "${ARGV${next}}" done)
        if(done EQUAL -1)
            string(FIND "${now}" "${ARGV${at}}" there)
            if(there EQUAL -1)
                message(FATAL_ERROR "ysfx has changed: ${file} no longer has what Kalibre corrects (0251): ${ARGV${at}}")
            endif()
            string(REPLACE "${ARGV${at}}" "${ARGV${next}}" now "${now}")
        endif()
    endforeach()
    if(NOT now STREQUAL was)
        file(WRITE ${file} "${now}")
    endif()
endfunction()
kalibre_correct_ysfx(${ysfx_SOURCE_DIR}/sources/ysfx_api_gfx.cpp
    "        return a | (b << 8) | (c << 16) | (d << 24);"
    "        uint32_t key = 0; for (uint8_t letter : {a, b, c, d}) if (letter) key = (key << 8) | letter; return key;"
    "    uint32_t window_state = 0;"
    "    uint32_t window_state = 0; bool asked_for_keys = false;"
    "    if (*p >= 1/*2*/) { // NOTE(jpc)"
    "    state->asked_for_keys = true;
    if (*p >= 1/*2*/) { // NOTE(jpc)"
    "        if (mods & (ysfx_mod_ctrl|ysfx_mod_alt))"
    "#ifdef __APPLE__
        const uint32_t command = ysfx_mod_super;
        if ((mods & ysfx_mod_ctrl) && !(mods & command)) mods = command; // the Mac's Control: a letter's number too
#else
        const uint32_t command = ysfx_mod_ctrl;
#endif
        if ((mods & command) && (mods & ysfx_mod_alt))"
    "        else if (mods & ysfx_mod_ctrl)"
    "        else if (mods & command)"
    "void ysfx_gfx_state_add_key(ysfx_gfx_state_t *state, uint32_t mods, uint32_t key, bool press)"
    "bool kalibre_ysfx_tells_modifiers(ysfx_gfx_state_t *state) { return state->asked_for_keys && (state->window_state & 2); }

void ysfx_gfx_state_add_key(ysfx_gfx_state_t *state, uint32_t mods, uint32_t key, bool press)")
kalibre_correct_ysfx(${ysfx_SOURCE_DIR}/sources/ysfx.cpp
    "void ysfx_gfx_update_mouse(ysfx_t *fx,"
    "#if !defined(YSFX_NO_GFX)
bool kalibre_ysfx_tells_modifiers(ysfx_gfx_state_t *state);
#endif
void ysfx_gfx_update_mouse(ysfx_t *fx,"
    "    if (mouse_cap) {  "
    "    if (mouse_cap || kalibre_ysfx_tells_modifiers(fx->gfx.state.get())) {")
# Another (0199, layer 4) corrected ysfx's own JUCE view of a JSFX's drawing, which
# the tests compared Kalibre's own with until JUCE went (0199 layer 7, piece 9).
set(YSFX_PLUGIN OFF CACHE BOOL "" FORCE)
set(YSFX_GFX ON CACHE BOOL "" FORCE)
set(YSFX_TESTS OFF CACHE BOOL "" FORCE)
set(YSFX_TOOLS OFF CACHE BOOL "" FORCE)
set(YSFX_SKIP_CHECKSUM ON CACHE BOOL "" FORCE)
add_subdirectory(${ysfx_SOURCE_DIR} ${ysfx_BINARY_DIR} EXCLUDE_FROM_ALL)
# ysfx sets the standard for what comes after it; Kalibre is C++20.
set(CMAKE_CXX_STANDARD 20)

# Dear ImGui (MIT): the window the family's ReaImGui tools draw (Starting
# Blocks, Starting Blocks Notation, Midi Catalogue), run by an embedded Lua on
# a stand-in for ReaImGui and drawn by Kalibre (decision 0068).
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.9b
    GIT_SHALLOW    TRUE)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
endif()
add_library(KalibreImGui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(KalibreImGui PUBLIC ${imgui_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine/LuaTool)
target_compile_definitions(KalibreImGui PUBLIC IMGUI_USER_CONFIG="ToolImConfig.h")
set_target_properties(KalibreImGui PROPERTIES POSITION_INDEPENDENT_CODE ON)

# On the Mac and Windows (decision 0129): ARA through VST3 there too.
if(APPLE OR WIN32)
    set(KALIBRE_ARA_DEFAULT ON)
else()
    set(KALIBRE_ARA_DEFAULT OFF)
endif()
option(KALIBRE_ARA "Host ARA plug-ins (Melodyne and others)" ${KALIBRE_ARA_DEFAULT})
if(KALIBRE_ARA)
    FetchContent_Declare(ara_sdk
        GIT_REPOSITORY https://github.com/Celemony/ARA_SDK.git
        GIT_TAG        releases/2.3.0
        GIT_SHALLOW    TRUE
        GIT_SUBMODULES ARA_API ARA_Library)
    FetchContent_GetProperties(ara_sdk)
    if(NOT ara_sdk_POPULATED)
        FetchContent_Populate(ara_sdk)
    endif()
endif()

# Every library's licence in one file, Licences.txt, shipped with each program (0199 layer 7, piece 3).
include(cmake/Licences.cmake)

#==============================================================================
# The engine and the window, shared by the app, its tests and the renderer.
#==============================================================================
add_library(KalibreApp STATIC
    Source/Framework/Folders.cpp
    Source/Engine/ClapFormat.cpp
    Source/Engine/PluginManager.cpp
    Source/Engine/PluginFormats.cpp
    Source/Engine/PluginApart.cpp
    Source/Engine/PluginApartWorkgroup.cpp
    Source/Engine/Vst3Host.cpp
    Source/Engine/LadspaHost.cpp
    $<$<NOT:$<PLATFORM_ID:Windows>>:${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine/Lv2Host.cpp>
    $<$<NOT:$<PLATFORM_ID:Windows>>:${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine/Lv2Instance.cpp>
    Source/Engine/AuHost.cpp
    Source/Engine/PluginApartWindow.cpp
    Source/Engine/PluginMenu.cpp
    Source/Engine/TrackProcessors.cpp
    Source/Engine/MorphProcessor.cpp
    Source/Engine/ContainerProcessor.cpp
    Source/Engine/MultibandProcessor.cpp
    Source/Engine/SplitProcessor.cpp
    Source/Engine/StereoSplitProcessor.cpp
    Source/Engine/DrumMachine.cpp
    Source/Engine/DrumMachineEditor.cpp
    Source/Engine/DeviceInstance.cpp
    Source/Engine/DevicePanel.cpp
    Source/Engine/GenericPanel.cpp
    Source/Engine/DrumPadsDevice.cpp
    Source/Engine/DrumPadsEditor.cpp
    Source/Engine/ClipLauncherDevice.cpp
    Source/Engine/ClipLauncherEditor.cpp
    Source/Engine/JsfxDevice.cpp
    Source/Engine/JsfxView.cpp
    Source/Engine/NoteSplitter.cpp
    Source/Engine/LuaTool/LuaTool.cpp
    Source/Engine/LuaTool/ToolSession.cpp
    Source/Engine/LuaTool/ImGuiLua.cpp
    Source/Engine/LuaTool/GfxTool.cpp
    Source/Engine/BuiltinInstruments.cpp
    Source/Engine/HardwareInsert.cpp
    Source/Engine/Mp3Writer.cpp
    Source/Engine/Warp.cpp
    Source/Engine/Engine.cpp
    Source/Engine/EngineSync.cpp
    Source/Engine/ParallelGraph.cpp
    Source/Engine/AheadTrack.cpp
    Source/Engine/OwnAudioDevice.cpp
    Source/Engine/OwnMidi.cpp
    Source/Engine/AudioFiles.cpp
    Source/Engine/AraHost.cpp
    Source/Engine/AraModel.cpp
    Source/Engine/SyncDevices.cpp
    Source/App/Theme.cpp
    Source/App/Uikf.cpp
    Source/App/Parts.cpp
    Source/App/OwnFilePanelsWin.cpp     # Windows' own Open and Save panels (0199 layer 5); what they set, on every system
    Source/App/OwnFilePanelsLinux.cpp   # Linux's (kdialog or zenity); what they run, on every system
    Source/App/Controller.cpp
    Source/App/ControllerRecording.cpp
    Source/App/ControllerFiles.cpp
    Source/App/ControllerTracks.cpp
    Source/App/ControllerAutomation.cpp
    Source/App/ReaperScripts.cpp
    Source/App/AudioEditing.cpp
    Source/App/TransientQuestion.cpp
    Source/App/WarpMenu.cpp
    Source/App/Presets.cpp
    Source/App/ProjectFiles.cpp
    Source/App/NoteFixing.cpp
    Source/App/Listening.cpp
    Source/App/Orchestra.cpp
    Source/App/OrchestraDialogs.cpp
    Source/App/SampleEditor.cpp
    Source/App/OfflineFxView.cpp
    Source/App/MetersView.cpp
    Source/App/PluginManagerView.cpp
    Source/App/PluginPictures.cpp
    Source/App/SwipeWatch.cpp
    Source/App/KontaktLoad.cpp
    Source/App/PatchSources.cpp
    Source/App/ArticulationManagerView.cpp
    Source/App/NoteSplitterEditor.cpp
    Source/App/CrashReports.cpp
    Source/App/VideoView.cpp
    Source/App/Keys.cpp
    Source/App/KeysPanel.cpp
    Source/App/TopBar.cpp
    Source/App/Arrange.cpp
    Source/App/PianoRoll.cpp
    Source/App/ToolPicker.cpp
    Source/App/ArrangeTools.cpp
    Source/App/PianoRollTools.cpp
    Source/App/CcLanes.cpp
    Source/App/PatternEditors.cpp
    Source/App/NotationView.cpp
    Source/App/DeviceRack.cpp
    Source/App/Mixer.cpp
    Source/App/LowerZone.cpp Source/App/Lively.cpp
    Source/App/Browser.cpp
    Source/App/LibraryScanner.cpp
    Source/App/PreviewPlayer.cpp
    Source/App/LibraryView.cpp
    Source/App/LibraryFolders.cpp
    Source/App/StartScreen.cpp
    Source/App/ThemeManager.cpp
    Source/App/GalaxyMap.cpp
    Source/App/MainView.cpp
    Source/App/MainWindow.cpp
    Source/App/Menus.cpp
    Source/App/AgentTools.cpp
    Source/App/RandomSongs.cpp
    Source/App/McpServer.cpp
    Source/App/Surfaces.cpp
    Source/App/StudioPanel.cpp
    Source/App/AudioSetup.cpp
    Source/App/PluginWindow.cpp
    Source/App/SettingsWindow.cpp
    Source/App/SettingsWindows.cpp
    Source/App/BattlePass.cpp)
# ScaleView (KallumS/ScaleView, GPL-3.0, decision 0093): Kalibre's own copy
# since 0199's layer 4 (ScaleViewDevice, ScaleViewPanel). The family's JUCE
# source (ThirdParty/ScaleView) isn't built since JUCE went (0199 layer 7,
# piece 9): the tests keep its answers, and tools/update_engines.py brings its
# new versions there, to show what changed.
target_sources(KalibreApp PRIVATE Source/Engine/ScaleViewDevice.cpp Source/Engine/ScaleViewPanel.cpp)
# The Notepad (decision 0216): Kalibre's own, its panel with it.
target_sources(KalibreApp PRIVATE Source/Engine/Notepad.cpp)

# Instant Virtual Instrument (KallumS/Instant-Virtual-Instrument, GPL-3.0), a
# built-in instrument (decision 0067): Kalibre's own copy since 0199's layer 4
# (Source/Engine/Ivi: its engine, processor and window). The family's JUCE
# source (ThirdParty/InstantVirtualInstrument) isn't built since JUCE went
# (0199 layer 7, piece 9): the tests keep its answers (References/ivi/).
file(GLOB IVI_OWN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine/Ivi/*.cpp)
target_sources(KalibreApp PRIVATE ${IVI_OWN_SOURCES} Source/Engine/InstantVirtualInstrument.cpp)

if(APPLE)
    target_sources(KalibreApp PRIVATE Source/Engine/NetworkMidiMac.mm Source/App/SwipeWatchMac.mm Source/Engine/PluginApartWindowMac.mm Source/Engine/AuHost.mm Source/Engine/Lv2UiMac.mm Source/App/FilePanelsMac.mm
                                      Source/App/PluginPicturesMac.mm Source/App/KontaktDropMac.mm Source/App/MenusMac.mm Source/App/OwnFilePanelsMac.mm)
    set_source_files_properties(Source/App/MenusMac.mm Source/App/OwnFilePanelsMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(KalibreApp PRIVATE "-framework CoreMIDI" sqlite3)   # the players' own lists (0183)
elseif(WIN32)
    # Windows (decision 0129): the scanner's helper and crash reports of its own.
    target_sources(KalibreApp PRIVATE Source/Engine/NetworkMidiRtp.cpp Source/Engine/NetworkMidiDnsWin.cpp Source/App/SwipeWatchWin.cpp
                                      Source/App/FilePanelsOther.cpp Source/Engine/HelperProcessWin.cpp
                                      Source/App/CrashReportsWin.cpp Source/App/PluginPicturesWin.cpp Source/App/KontaktDropOther.cpp)
    target_link_libraries(KalibreApp PRIVATE dnsapi winsqlite3)   # the network MIDI session announced (0129); the players' own lists (0183)
else()
    # Linux (decision 0139): plug-in windows cut to their panel with X's SHAPE,
    # pictures read from the screen through X11 (0138); LV2 and LADSPA plug-ins
    # besides VST3 and CLAP; JACK (and PipeWire's JACK) besides ALSA.
    target_sources(KalibreApp PRIVATE Source/Engine/NetworkMidiRtp.cpp Source/App/SwipeWatchLinux.cpp Source/App/FilePanelsOther.cpp
                                      Source/App/PluginPicturesLinux.cpp Source/App/KontaktDropOther.cpp
                                      Source/Engine/Lv2UiLinux.cpp)   # an LV2 plug-in's window's host window (0199 layer 4)
    find_package(X11 REQUIRED)
    target_link_libraries(KalibreApp PRIVATE X11::X11 X11::Xext)
    # Kalibre's own window is the only one since JUCE's went (0199 layer 7, piece 6):
    # the app needs X11's, Cairo's and Pango's headers (the core build doesn't).
    if(NOT KF_OWN_WINDOW_FOUND)
        message(FATAL_ERROR "Kalibre's window needs libx11-dev, libcairo2-dev and libpango1.0-dev (pangocairo, cairo-xlib, x11)")
    endif()
endif()

# The SDKs Kalibre's own hosts are written on (0199 layer 7: Kalibre's copies, found first).
target_include_directories(KalibreApp BEFORE PUBLIC ${KALIBRE_VST3_SDK} ${KALIBRE_LV2_INCLUDES})
# Their code, which JUCE's library compiled inside itself until it went (0199 layer 7,
# piece 9): LV2's libraries, each file of theirs alone, as their own builds build them
# (their settings in ThirdParty/lv2/lv2_settings.h), and the few parts of the VST3 SDK
# Kalibre's host calls on: ids, the interfaces' names, the module's description read.
# zix, the small library lilv and sord stand on (theirs since lilv 0.26 and sord 0.16.16;
# updated on 21 December 2026), with the system settings its own build gives.
set(KALIBRE_ZIX ${KALIBRE_LV2}/zix/src)
set(_zix allocator btree bump_allocator digest errno_status filesystem hash path ring status string_view system tree)
list(TRANSFORM _zix PREPEND ${KALIBRE_ZIX}/)
list(TRANSFORM _zix APPEND .c)
if(WIN32)
    list(APPEND _zix ${KALIBRE_ZIX}/win32/environment_win32.c ${KALIBRE_ZIX}/win32/filesystem_win32.c
                     ${KALIBRE_ZIX}/win32/system_win32.c ${KALIBRE_ZIX}/win32/win32_util.c
                     ${KALIBRE_ZIX}/win32/sem_win32.c ${KALIBRE_ZIX}/win32/thread_win32.c)
else()
    list(APPEND _zix ${KALIBRE_ZIX}/posix/environment_posix.c ${KALIBRE_ZIX}/posix/filesystem_posix.c
                     ${KALIBRE_ZIX}/posix/system_posix.c ${KALIBRE_ZIX}/posix/thread_posix.c)
    if(APPLE)
        list(APPEND _zix ${KALIBRE_ZIX}/darwin/sem_darwin.c)
    else()
        list(APPEND _zix ${KALIBRE_ZIX}/posix/sem_posix.c)
    endif()
endif()
add_library(KalibreZix STATIC ${_zix})
target_include_directories(KalibreZix PUBLIC ${KALIBRE_LV2}/zix PRIVATE ${KALIBRE_ZIX})
target_compile_definitions(KalibreZix PUBLIC ZIX_STATIC PRIVATE ZIX_INTERNAL)
if(APPLE)
    # zix_config.h takes POSIX 2001 to mean posix_fadvise, which the Mac lacks (its own
    # build checks each by compiling)
    target_compile_definitions(KalibreZix PRIVATE _DARWIN_C_SOURCE HAVE_POSIX_FADVISE=0)
elseif(WIN32)
    target_compile_definitions(KalibreZix PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN OEMRESOURCE)
else()
    target_compile_definitions(KalibreZix PRIVATE _GNU_SOURCE _POSIX_C_SOURCE=200809L _XOPEN_SOURCE=600)
endif()
set_target_properties(KalibreZix PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(KalibreZix PRIVATE /w)
    target_compile_definitions(KalibreZix PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(KalibreZix PRIVATE -w)
endif()
if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(KalibreZix PUBLIC Threads::Threads)
endif()

set(_lv2libs
    serd/src/base64.c serd/src/byte_source.c serd/src/env.c serd/src/n3.c serd/src/node.c
    serd/src/read_utf8.c serd/src/reader.c serd/src/string.c serd/src/system.c serd/src/uri.c
    serd/src/writer.c
    sord/src/sord.c sord/src/syntax.c
    sratom/src/sratom.c
    lilv/src/collections.c lilv/src/dylib.c lilv/src/instance.c lilv/src/lib.c
    lilv/src/load_skimmer.c lilv/src/node.c lilv/src/node_hash.c lilv/src/node_skimmer.c
    lilv/src/plugin.c lilv/src/pluginclass.c lilv/src/port.c lilv/src/query.c
    lilv/src/scalepoint.c lilv/src/state.c lilv/src/string_util.c lilv/src/syntax_skimmer.c
    lilv/src/sys_util.c lilv/src/type_skimmer.c lilv/src/ui.c lilv/src/uris.c lilv/src/world.c)
list(TRANSFORM _lv2libs PREPEND ${KALIBRE_LV2}/)
add_library(KalibreLv2Libs STATIC ${_lv2libs})
target_include_directories(KalibreLv2Libs PUBLIC ${KALIBRE_LV2_INCLUDES})
target_link_libraries(KalibreLv2Libs PUBLIC KalibreZix)
# Built in, not as DLLs: without these Windows' headers declare every function dllimport
# (Build 916's sord). PUBLIC, so Kalibre's LV2 hosting reads them the same way.
target_compile_definitions(KalibreLv2Libs PUBLIC SERD_STATIC SORD_STATIC SRATOM_STATIC LILV_STATIC ZIX_STATIC
    PRIVATE SERD_INTERNAL SORD_INTERNAL SRATOM_INTERNAL LILV_INTERNAL LILV_DYN_MANIFEST)
if(UNIX AND NOT APPLE)
    target_compile_definitions(KalibreLv2Libs PRIVATE _POSIX_C_SOURCE=200809L)
endif()
set_target_properties(KalibreLv2Libs PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(KalibreLv2Libs PRIVATE /w)
    target_compile_definitions(KalibreLv2Libs PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(KalibreLv2Libs PRIVATE -w)
endif()
if(UNIX)
    target_link_libraries(KalibreLv2Libs PUBLIC ${CMAKE_DL_LIBS} m)
endif()
target_sources(KalibreApp PRIVATE
    ${KALIBRE_VST3_SDK}/pluginterfaces/base/funknown.cpp ${KALIBRE_VST3_SDK}/pluginterfaces/base/coreiids.cpp
    ${KALIBRE_VST3_SDK}/public.sdk/source/vst/vstinitiids.cpp
    ${KALIBRE_VST3_SDK}/public.sdk/source/vst/moduleinfo/moduleinfoparser.cpp)
target_link_libraries(KalibreApp PUBLIC KalibreLv2Libs)
if(KALIBRE_ARA)
    target_include_directories(KalibreApp PUBLIC ${ara_sdk_SOURCE_DIR})
endif()
target_include_directories(KalibreApp PUBLIC
    Source/Framework Source/App Source/Engine
    ${ysfx_SOURCE_DIR}/plugin
    ${clap_SOURCE_DIR}/include)
target_link_libraries(KalibreApp
    PUBLIC
        ysfx::ysfx
        KalibreImGui
        KalibreCore
        KalibreFramework
        signalsmith-stretch
        Ableton::Link
    PRIVATE
        kalibre_config_flags)

target_compile_definitions(KalibreApp PUBLIC
    KALIBRE_HOSTS_ARA=$<IF:$<BOOL:${KALIBRE_ARA}>,1,0>   # Kalibre's own hosts host ARA (0199 layer 7)
    KALIBRE_BUILD=${KALIBRE_BUILD}
    KALIBRE_VERSION="${PROJECT_VERSION}")

#==============================================================================
# The app, made by Kalibre's own CMake (0199 layer 7, piece 2), where and as
# JUCE's juce_add_gui_app made it: on the Mac Kalibre.app, its Info.plist
# (Resources/Info.plist.in, key for key JUCE's), icon (Resources/AppIcon.icns,
# the one JUCE made from Icon.png) and PkgInfo; on Windows a windowed program
# with its icon and version (Resources/Kalibre.rc.in, as JUCE wrote them); on
# Linux a program. Each in <target>_artefacts/<config>, as JUCE put them.
function(kalibre_program target)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${target}_artefacts/$<CONFIG>"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${target}_artefacts/$<CONFIG>"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${target}_artefacts/$<CONFIG>")
    # Every library's licence goes with it: in the app's Resources on the Mac, beside the program elsewhere.
    get_target_property(bundle ${target} MACOSX_BUNDLE)
    if(APPLE AND bundle)
        target_sources(${target} PRIVATE ${KALIBRE_LICENCES})
        set_source_files_properties(${KALIBRE_LICENCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    else()
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KALIBRE_LICENCES} "$<TARGET_FILE_DIR:${target}>/Licences.txt")
    endif()
endfunction()

set(KALIBRE_PLIST_VERSION ${PROJECT_VERSION})
# The Mac keeps the build in a number of its own (CFBundleVersion), which picks the newest of several copies:
# it was 958.0.0 before 1.0.0 (0234), so it goes on from there. Windows takes it fourth.
set(KALIBRE_PLIST_BUILD ${KALIBRE_BUILD})
string(REPLACE "." "," KALIBRE_RC_VERSION "${PROJECT_VERSION}.${KALIBRE_BUILD}")
add_executable(Kalibre WIN32 MACOSX_BUNDLE Source/App/Main.cpp)
kalibre_program(Kalibre)
if(APPLE)
    configure_file(Resources/Info.plist.in ${CMAKE_BINARY_DIR}/KalibreResources/Info.plist @ONLY)
    set(KALIBRE_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/AppIcon.icns)
    target_sources(Kalibre PRIVATE ${KALIBRE_ICNS})
    set_source_files_properties(${KALIBRE_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Kalibre PROPERTIES
        OUTPUT_NAME Kalibre
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/KalibreResources/Info.plist)
    file(WRITE ${CMAKE_BINARY_DIR}/KalibreResources/PkgInfo "APPL????")
    add_custom_command(TARGET Kalibre POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/KalibreResources/PkgInfo "$<TARGET_BUNDLE_CONTENT_DIR:Kalibre>/PkgInfo")
elseif(WIN32)
    set(KALIBRE_ICON_ICO Icon.ico)
    configure_file(Resources/Kalibre.rc.in ${CMAKE_BINARY_DIR}/KalibreResources/Kalibre.rc @ONLY)
    configure_file(Resources/Icon.ico ${CMAKE_BINARY_DIR}/KalibreResources/Icon.ico COPYONLY)
    target_sources(Kalibre PRIVATE ${CMAKE_BINARY_DIR}/KalibreResources/Kalibre.rc
                                   Source/App/MainWin.cpp)   # a windowed program starts at WinMain (0129)
endif()
target_link_libraries(Kalibre PRIVATE
    KalibreApp
    kalibre_config_flags
    kalibre_warning_flags)

#==============================================================================
# The window's own tests, and a tool that draws the real window into PNGs
# (so a change can be seen from a Linux container, decision 0023).
if(KALIBRE_BUILD_TESTS)
    add_executable(KalibreAppTests Tests/App/TestAppMain.cpp)
    target_sources(KalibreAppTests PRIVATE Tests/App/StackSize.cpp)
    if(MSVC)
        # 8 MB of stack, as the Mac and Linux give a program: a test holding two engines
        # and main views needs about 1 MB, all Windows gives (Build 911 ran out; 0199 layer 7, piece 9).
        target_link_options(KalibreAppTests PRIVATE /STACK:8388608)
    endif()
    kalibre_program(KalibreAppTests)
    target_sources(KalibreAppTests PRIVATE Tests/App/TestEngine.cpp Tests/App/TestWindow.cpp Tests/App/TestLively.cpp Tests/App/TestGalaxyMap.cpp Tests/App/TestDeclared.cpp Tests/App/TestStartScreen.cpp Tests/App/TestThemeManager.cpp Tests/App/TestHearing.cpp Tests/App/TestPerNote.cpp Tests/App/TestSurfaces.cpp Tests/App/TestBattlePass.cpp
    Tests/App/TestFiles.cpp Tests/App/TestPlugins.cpp Tests/App/TestTrackKinds.cpp Tests/App/TestContainer.cpp Tests/App/TestTools.cpp Tests/App/TestFamilyDevices.cpp
    Tests/App/TestNeutral.cpp Tests/App/TestOrchestra.cpp Tests/App/TestPatches.cpp Tests/App/TestLibrary.cpp Tests/App/TestAgents.cpp Tests/App/TestRandom.cpp Tests/App/TestDrums.cpp Tests/App/TestDrumPads.cpp Tests/App/TestNetworkMidi.cpp
    Tests/App/TestUatFound.cpp Tests/App/TestUat23.cpp Tests/App/TestNotepad.cpp Tests/App/TestResampling.cpp Tests/App/TestAudioUat.cpp Tests/App/TestAudioUatTwo.cpp Tests/App/TestTrackHelpers.cpp
    Tests/App/TestReview.cpp Tests/App/TestKeepingSafe.cpp Tests/App/TestKeptWhole.cpp Tests/App/TestWarpModes.cpp Tests/App/TestModulators.cpp Tests/App/TestClipLauncher.cpp Tests/App/TestActivityLog.cpp Tests/App/TestPictures.cpp
    Tests/App/TestApartPlugins.cpp Tests/App/TestResting.cpp Tests/App/TestAhead.cpp Tests/App/TestFader.cpp Tests/App/TestOwnHosting.cpp Tests/App/TestOwnLadspa.cpp Tests/App/TestOwnLv2.cpp Tests/App/TestOwnDevices.cpp Tests/App/TestOwnDevicesLinux.cpp Tests/App/TestOwnDevicesWindows.cpp Tests/App/TestOwnMidi.cpp Tests/App/TestJuceGone.cpp Tests/App/TestText.cpp Tests/App/TestOwnFiles.cpp Tests/App/TestOwnThreads.cpp Tests/App/TestOwnXml.cpp Tests/App/TestOwnState.cpp Tests/App/TestOwnStreams.cpp Tests/App/TestOwnNetwork.cpp Tests/App/TestOwnLeftovers.cpp Tests/App/TestOwnTextFiles.cpp Tests/App/TestOwnImage.cpp
    Tests/App/TestOwnAudioFiles.cpp Tests/App/TestOwnDraw.cpp Tests/App/TestOwnUi.cpp Tests/App/TestOwnSystem.cpp Tests/App/TestOwnContainers.cpp Tests/App/TestOwnApp.cpp Tests/App/TestDrawnMenus.cpp Tests/App/TestOwnWindowLinux.cpp Tests/App/TestOwnWindowWin.cpp Tests/App/TestOwnFilePanels.cpp Tests/App/TestOwnFonts.cpp Tests/App/TestOwnScreens.cpp Tests/App/TestOwnShapes.cpp Tests/App/TestOwnLook.cpp
    Tests/App/TestAra.cpp Tests/App/TestOwnSoundTypes.cpp Tests/App/TestOwnDeviceManager.cpp Tests/App/TestDeviceInstance.cpp Tests/App/TestDevicePanel.cpp Tests/App/TestResizing.cpp Tests/App/TestChannelSet.cpp Tests/App/TestGenericPanel.cpp Tests/App/TestTreeView.cpp Tests/App/TestTransform.cpp Tests/App/TestOwnParameterAttachment.cpp
    Tests/App/TestAraModel.cpp)
    # Instant Virtual Instrument held to its original's answers, kept (References/ivi/).
    target_sources(KalibreAppTests PRIVATE Tests/App/TestIvi.cpp)
    target_include_directories(KalibreAppTests PRIVATE Tests)
    if(APPLE)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestKontaktDropMac.mm Tests/App/TestOwnWindowMac.mm Tests/App/TestNativeCutMac.mm Tests/App/TestOwnLeftoversMac.mm Tests/App/TestUatMac.mm Tests/App/TestEachPluginMac.mm Tests/App/TestOwnClipboardMac.mm)
        set_source_files_properties(Tests/App/TestKontaktDropMac.mm Tests/App/TestOwnWindowMac.mm Tests/App/TestNativeCutMac.mm Tests/App/TestOwnLeftoversMac.mm Tests/App/TestUatMac.mm Tests/App/TestEachPluginMac.mm Tests/App/TestOwnClipboardMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    endif()
    if(WIN32)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestCrashWin.cpp Tests/App/TestOwnLeftoversWin.cpp)
        target_link_libraries(KalibreAppTests PRIVATE dbghelp)
    endif()
    target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(KalibreAppTests PRIVATE KalibreApp kalibre_config_flags)
    add_test(NAME App COMMAND KalibreAppTests)

    add_executable(KalibreRender tools/RenderWindow.cpp)
    kalibre_program(KalibreRender)
    target_compile_definitions(KalibreRender PRIVATE KALIBRE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(KalibreRender PRIVATE KalibreApp kalibre_config_flags)

    # How fast Kalibre is, measured the same way on every build (decision 0191,
    # docs/framework/benchmark.md). Run on CI from the Release builds.
    add_executable(KalibreBench tools/Bench.cpp)
    kalibre_program(KalibreBench)
    target_link_libraries(KalibreBench PRIVATE KalibreApp kalibre_config_flags)

    # The test plug-ins (0192 layer 6; 0199 layer 7, piece 4; Tests/Plugin/Own,
    # docs/framework/test-plugins.md), on the formats' own interfaces: Kalibre's own
    # hosting is held by them to what JUCE's hosting of JUCE's made ones answered,
    # kept in Tests/App/References/ (JUCE's made ones went with JUCE, piece 9).
    # Never installed: the tests load them from here.
    set(KALIBRE_OWN_PLUGINS ${CMAKE_BINARY_DIR}/test-plugins)
    set(KALIBRE_VST3_SDK_SOURCES
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/funknown.cpp
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/coreiids.cpp
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/ustring.cpp
        ${KALIBRE_VST3_SDK}/public.sdk/source/vst/vstinitiids.cpp)
    # Their version is the build's, as JUCE's made ones' (Build 894: "894.0.0"), in their code,
    # Info.plists and moduleinfo.json (made from Tests/Plugin/Own's, @KT_VERSION@ filled in).
    set(KT_VERSION ${KALIBRE_BUILD}.0.0)
    math(EXPR KT_VERSION_INT "${KALIBRE_BUILD} * 65536")
    set(KT_MADE ${CMAKE_BINARY_DIR}/OwnTestPlugins)
    foreach(_kt_file Vst3Info.plist AraVst3Info.plist AuInfo.plist moduleinfo.json AraModuleinfo.json)
        configure_file(Tests/Plugin/Own/${_kt_file} ${KT_MADE}/${_kt_file} @ONLY)
    endforeach()
    function(kalibre_own_test_plugin target)
        target_include_directories(${target} PRIVATE ${KALIBRE_VST3_SDK} Tests/Plugin/Own)
        target_compile_definitions(${target} PRIVATE KT_VERSION="${KT_VERSION}")
        set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN TRUE)
        if(APPLE)
            target_sources(${target} PRIVATE Tests/Plugin/Own/ViewMac.mm)
            set_source_files_properties(Tests/Plugin/Own/ViewMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
            target_link_libraries(${target} PRIVATE "-framework AppKit" "-framework CoreFoundation")
        elseif(WIN32)
            target_sources(${target} PRIVATE Tests/Plugin/Own/ViewWin.cpp)
            target_link_libraries(${target} PRIVATE user32 gdi32 shell32)
        else()
            target_sources(${target} PRIVATE Tests/Plugin/Own/ViewLinux.cpp)
            target_link_libraries(${target} PRIVATE X11 pthread)
        endif()
    endfunction()

    set(KALIBRE_OWN_VST3 "${KALIBRE_OWN_PLUGINS}/VST3/Kalibre Test Plugin.vst3")
    add_library(KalibreOwnTestPluginVST3 MODULE Tests/Plugin/Own/Vst3.cpp Tests/Plugin/Own/Later.cpp ${KALIBRE_VST3_SDK_SOURCES})
    kalibre_own_test_plugin(KalibreOwnTestPluginVST3)
    target_compile_definitions(KalibreOwnTestPluginVST3 PRIVATE KT_VIEW_CLASS=KalibreTestPluginViewVST3)
    if(APPLE)
        set_target_properties(KalibreOwnTestPluginVST3 PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION vst3 OUTPUT_NAME "Kalibre Test Plugin"
            MACOSX_BUNDLE_INFO_PLIST ${KT_MADE}/Vst3Info.plist
            LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_PLUGINS}/VST3")
        target_sources(KalibreOwnTestPluginVST3 PRIVATE ${KT_MADE}/moduleinfo.json)
        set_source_files_properties(${KT_MADE}/moduleinfo.json PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        add_custom_command(TARGET KalibreOwnTestPluginVST3 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E echo_append "BNDL????" > "${KALIBRE_OWN_VST3}/Contents/PkgInfo")
    else()
        if(WIN32)
            set(_kt_arch x86_64-win)
            set(_kt_suffix .vst3)
        else()
            set(_kt_arch ${CMAKE_SYSTEM_PROCESSOR}-linux)
            set(_kt_suffix .so)
        endif()
        set_target_properties(KalibreOwnTestPluginVST3 PROPERTIES PREFIX "" SUFFIX ${_kt_suffix} OUTPUT_NAME "Kalibre Test Plugin"
            LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_VST3}/Contents/${_kt_arch}"
            LIBRARY_OUTPUT_DIRECTORY_DEBUG "${KALIBRE_OWN_VST3}/Contents/${_kt_arch}"
            LIBRARY_OUTPUT_DIRECTORY_RELEASE "${KALIBRE_OWN_VST3}/Contents/${_kt_arch}")
        add_custom_command(TARGET KalibreOwnTestPluginVST3 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KT_MADE}/moduleinfo.json "${KALIBRE_OWN_VST3}/Contents/Resources/moduleinfo.json")
    endif()
    add_dependencies(KalibreAppTests KalibreOwnTestPluginVST3)
    target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_VST3="${KALIBRE_OWN_VST3}")

    if(NOT WIN32)   # the LV2, on LV2's own C interface; its bundle's files written by it, as JUCE's are
        set(KALIBRE_OWN_LV2 "${KALIBRE_OWN_PLUGINS}/LV2/Kalibre Test Plugin.lv2")
        add_library(KalibreOwnTestPluginLV2 MODULE Tests/Plugin/Own/Lv2.cpp Tests/Plugin/Own/Later.cpp)
        kalibre_own_test_plugin(KalibreOwnTestPluginLV2)
        target_include_directories(KalibreOwnTestPluginLV2 PRIVATE ${KALIBRE_LV2}/lv2)
        target_compile_definitions(KalibreOwnTestPluginLV2 PRIVATE KT_VIEW_CLASS=KalibreTestPluginViewLV2)
        set_target_properties(KalibreOwnTestPluginLV2 PROPERTIES PREFIX "lib" SUFFIX ".so" OUTPUT_NAME "Kalibre Test Plugin"
            LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_LV2}" LIBRARY_OUTPUT_DIRECTORY_DEBUG "${KALIBRE_OWN_LV2}"
            LIBRARY_OUTPUT_DIRECTORY_RELEASE "${KALIBRE_OWN_LV2}")
        add_executable(KalibreLv2Recall Tests/Plugin/Own/Lv2Recall.cpp)
        target_link_libraries(KalibreLv2Recall PRIVATE ${CMAKE_DL_LIBS})
        target_include_directories(KalibreLv2Recall PRIVATE ${KALIBRE_LV2}/lv2)
        add_custom_command(TARGET KalibreOwnTestPluginLV2 POST_BUILD
            COMMAND KalibreLv2Recall "$<TARGET_FILE:KalibreOwnTestPluginLV2>")
        add_dependencies(KalibreOwnTestPluginLV2 KalibreLv2Recall)
        add_dependencies(KalibreAppTests KalibreOwnTestPluginLV2)
        target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_LV2="${KALIBRE_OWN_LV2}")
    endif()
    if(APPLE)   # the Audio Unit, on Apple's Audio Unit SDK
        set(KALIBRE_AUSDK ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/AudioUnitSDK)
        set(KALIBRE_OWN_AU "${KALIBRE_OWN_PLUGINS}/AU/Kalibre Test Plugin.component")
        set(_kalibre_ausdk_files AUBase AUBuffer AUBufferAllocator AUInputElement AUMIDIBase AUOutputElement
            AUPlugInDispatch AUScopeElement ComponentBase MusicDeviceBase)
        list(TRANSFORM _kalibre_ausdk_files PREPEND ${KALIBRE_AUSDK}/src/AudioUnitSDK/)
        list(TRANSFORM _kalibre_ausdk_files APPEND .cpp)
        add_library(KalibreOwnTestPluginAU MODULE Tests/Plugin/Own/Au.mm Tests/Plugin/Own/Later.cpp ${_kalibre_ausdk_files})
        kalibre_own_test_plugin(KalibreOwnTestPluginAU)
        # The SDK (1.4.0) is written for C++23 (its std::expected); only this plug-in builds it.
        set_target_properties(KalibreOwnTestPluginAU PROPERTIES CXX_STANDARD 23 OBJCXX_STANDARD 23)
        target_include_directories(KalibreOwnTestPluginAU PRIVATE ${KALIBRE_AUSDK}/include)
        set_source_files_properties(Tests/Plugin/Own/Au.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
        target_compile_definitions(KalibreOwnTestPluginAU PRIVATE KT_VIEW_CLASS=KalibreTestPluginViewAU KT_AU_FACTORY_CLASS=KalibreTestPluginAUViewFactory)
        target_link_libraries(KalibreOwnTestPluginAU PRIVATE "-framework AudioToolbox" "-framework AudioUnit" "-framework CoreAudio" "-framework CoreMIDI" "-framework Foundation")
        set_target_properties(KalibreOwnTestPluginAU PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION component OUTPUT_NAME "Kalibre Test Plugin"
            MACOSX_BUNDLE_INFO_PLIST ${KT_MADE}/AuInfo.plist
            LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_PLUGINS}/AU")
        add_custom_command(TARGET KalibreOwnTestPluginAU POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E echo_append "BNDL????" > "${KALIBRE_OWN_AU}/Contents/PkgInfo")
        add_dependencies(KalibreAppTests KalibreOwnTestPluginAU)
    endif()
    if(APPLE)
        target_link_libraries(KalibreAppTests PRIVATE "-framework CoreMIDI")
        target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_AU="${KALIBRE_OWN_AU}")
    endif()

    # A CLAP for the tests only (0199, layer 4): JUCE builds no CLAPs, so it's
    # written in CLAP's own API. Never installed: the tests load it from here.
    add_library(KalibreTestClap MODULE Tests/Plugin/TestClap.cpp)
    target_include_directories(KalibreTestClap PRIVATE ${clap_SOURCE_DIR}/include)
    set_target_properties(KalibreTestClap PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "Kalibre Test CLAP"
        CXX_VISIBILITY_PRESET hidden LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-clap"
        LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/test-clap" LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/test-clap")
    if(APPLE)   # its window (0199 layer 4)
        target_sources(KalibreTestClap PRIVATE Tests/Plugin/TestClapGuiMac.mm)
        target_link_libraries(KalibreTestClap PRIVATE "-framework AppKit" "-framework QuartzCore")
    endif()
    add_dependencies(KalibreAppTests KalibreTestClap)
    target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_CLAP="$<TARGET_FILE:KalibreTestClap>")
    # Two CLAP instruments, one taking notes CLAP's own way, one asking for MPE (0208).
    foreach(_kind Notes MPE)
        add_library(KalibreTestClap${_kind} MODULE Tests/Plugin/TestClapNotes.cpp)
        target_include_directories(KalibreTestClap${_kind} PRIVATE ${clap_SOURCE_DIR}/include)
        set_target_properties(KalibreTestClap${_kind} PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "Kalibre Test CLAP ${_kind}"
            CXX_VISIBILITY_PRESET hidden LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-clap"
            LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/test-clap" LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/test-clap")
        add_dependencies(KalibreAppTests KalibreTestClap${_kind})
    endforeach()
    target_compile_definitions(KalibreTestClapMPE PRIVATE KALIBRE_TEST_CLAP_MPE=1)
    target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_CLAP_NOTES="$<TARGET_FILE:KalibreTestClapNotes>"
                                                       KALIBRE_TEST_CLAP_MPE="$<TARGET_FILE:KalibreTestClapMPE>")

    # A LADSPA library for the tests only (0199, layer 4), on the standard's own
    # interface: Kalibre's own LADSPA hosting held to JUCE's answers, kept (Linux),
    # and JUCE's rules (the Mac). Never installed.
    if(NOT WIN32)
        add_library(KalibreTestLadspa MODULE Tests/Plugin/TestLadspa.cpp)
        set_target_properties(KalibreTestLadspa PROPERTIES PREFIX "" SUFFIX ".so" OUTPUT_NAME "kalibre_test_ladspa"
            CXX_VISIBILITY_PRESET hidden LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test-ladspa"
            LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/test-ladspa" LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/test-ladspa")
        add_dependencies(KalibreAppTests KalibreTestLadspa)
        target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_TEST_LADSPA="$<TARGET_FILE:KalibreTestLadspa>")
    endif()

    # An ARA plug-in for the tests only (0192, layer 7): Kalibre's ARA calls
    # between processes are proved against ARA in Kalibre with it. Never installed.
    if(KALIBRE_ARA)
        # On VST3's own interfaces and ARA's own library (0199 layer 7, piece 4); the
        # ARA tests use it, held to what JUCE's made one answered, kept (References/ara/).
        set(KALIBRE_OWN_ARA_VST3 "${KALIBRE_OWN_PLUGINS}/VST3/Kalibre ARA Test Plugin.vst3")
        set(_kt_ara ${ara_sdk_SOURCE_DIR}/ARA_Library)
        add_library(KalibreOwnAraTestPluginVST3 MODULE Tests/Plugin/Own/AraVst3.cpp Tests/Plugin/Own/Later.cpp ${KALIBRE_VST3_SDK_SOURCES}
            ${_kt_ara}/PlugIn/ARAPlug.cpp ${_kt_ara}/Dispatch/ARAPlugInDispatch.cpp
            ${_kt_ara}/Utilities/ARAPitchInterpretation.cpp ${_kt_ara}/Utilities/ARAChannelFormat.cpp ${_kt_ara}/Debug/ARADebug.c)
        target_include_directories(KalibreOwnAraTestPluginVST3 PRIVATE ${KALIBRE_VST3_SDK} Tests/Plugin/Own ${ara_sdk_SOURCE_DIR})
        target_compile_definitions(KalibreOwnAraTestPluginVST3 PRIVATE KT_VIEW_CLASS=KalibreAraTestPluginView KT_VERSION="${KT_VERSION}")
        set_target_properties(KalibreOwnAraTestPluginVST3 PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN TRUE)
        if(APPLE)
            set_target_properties(KalibreOwnAraTestPluginVST3 PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION vst3 OUTPUT_NAME "Kalibre ARA Test Plugin"
                MACOSX_BUNDLE_INFO_PLIST ${KT_MADE}/AraVst3Info.plist
                LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_PLUGINS}/VST3")
            target_link_libraries(KalibreOwnAraTestPluginVST3 PRIVATE "-framework CoreFoundation")
            add_custom_command(TARGET KalibreOwnAraTestPluginVST3 POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E echo_append "BNDL????" > "${KALIBRE_OWN_ARA_VST3}/Contents/PkgInfo"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KT_MADE}/AraModuleinfo.json "${KALIBRE_OWN_ARA_VST3}/Contents/Resources/moduleinfo.json")
        else()
            set_target_properties(KalibreOwnAraTestPluginVST3 PROPERTIES PREFIX "" SUFFIX .vst3 OUTPUT_NAME "Kalibre ARA Test Plugin"
                LIBRARY_OUTPUT_DIRECTORY "${KALIBRE_OWN_ARA_VST3}/Contents/x86_64-win"
                LIBRARY_OUTPUT_DIRECTORY_DEBUG "${KALIBRE_OWN_ARA_VST3}/Contents/x86_64-win"
                LIBRARY_OUTPUT_DIRECTORY_RELEASE "${KALIBRE_OWN_ARA_VST3}/Contents/x86_64-win")
            target_link_libraries(KalibreOwnAraTestPluginVST3 PRIVATE user32)
            add_custom_command(TARGET KalibreOwnAraTestPluginVST3 POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KT_MADE}/AraModuleinfo.json "${KALIBRE_OWN_ARA_VST3}/Contents/Resources/moduleinfo.json")
        endif()
        add_dependencies(KalibreAppTests KalibreOwnAraTestPluginVST3)
        target_compile_definitions(KalibreAppTests PRIVATE KALIBRE_ARA_TEST_VST3="${KALIBRE_OWN_ARA_VST3}")
    endif()
endif()
