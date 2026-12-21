# Every licence Kalibre's programs carry, in one file (0199 layer 7, piece 3):
# Licences.txt, shipped beside the program (in Kalibre.app's Resources on the
# Mac) and shown by About Kalibre's Licences... button. Made when the build is
# configured, from each library's own licence file where it lies (ThirdParty/,
# Engines/, and what CMake downloads), so a new version brings its own text.
# Resources/licences/README.txt is its opening.

set(KALIBRE_LICENCES ${CMAKE_BINARY_DIR}/KalibreResources/Licences.txt)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/Resources/licences/README.txt _kalibre_licences_text)
set(_kalibre_licences_body "")
set(_kalibre_licences_list "")

# One library: its name and what it is, a note (where it came from, what Kalibre changed), its licence file(s).
function(kalibre_licence title note)
    set(body "")
    foreach(f ${ARGN})
        if(NOT EXISTS "${f}")
            message(FATAL_ERROR "Licences.cmake: ${title}'s licence isn't at ${f}")
        endif()
        file(READ "${f}" text)
        string(APPEND body "${text}\n")
    endforeach()
    set(_kalibre_licences_list "${_kalibre_licences_list}  - ${title}\n" PARENT_SCOPE)
    set(_kalibre_licences_body "${_kalibre_licences_body}\n==============================================================================\n${title}\n${note}\n------------------------------------------------------------------------------\n\n${body}" PARENT_SCOPE)
endfunction()

set(_tp ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty)
set(_en ${CMAKE_CURRENT_SOURCE_DIR}/Engines)
set(_deps ${FETCHCONTENT_BASE_DIR})

kalibre_licence("FLAC 1.5.0 (reading and writing FLAC)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/flac; JUCE_UPSTREAM.txt there says what JUCE changed: includes made relative, warnings quietened, one NEON function for MSVC). Kalibre gives its global names a kf_ prefix when it builds them." "${_tp}/codecs/flac/Flac Licence.txt")
kalibre_licence("libogg 1.3.6 (Ogg files)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/ogg). Names prefixed kf_ when built." "${_tp}/codecs/ogg/COPYING")
kalibre_licence("libvorbis 1.3.7 (Ogg Vorbis)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/vorbis; JUCE's changes marked in its files). Names prefixed kf_ when built." "${_tp}/codecs/vorbis/COPYING")
kalibre_licence("libopus 1.6.1 (Opus)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/opus/opus). Names prefixed kf_ when built." "${_tp}/codecs/opus/opus/COPYING")
kalibre_licence("libopusenc 0.3 (writing Opus)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/opus/libopusenc), with its Speex resampler. Names prefixed kf_ when built." "${_tp}/codecs/opus/libopusenc/COPYING")
kalibre_licence("opusfile 0.12 (Opus files)" "From the copy JUCE 9.0.5 carried (ThirdParty/codecs/opus/opusfile). Names prefixed kf_ when built." "${_tp}/codecs/opus/opusfile/COPYING")
kalibre_licence("zlib 1.4 (zips and squeezed data)" "Unchanged but for JUCE's two include guards, marked JUCE CHANGE (ThirdParty/zlib). Built with zlib's own Z_PREFIX." "${_tp}/zlib/LICENSE")
kalibre_licence("Steinberg's VST 3 SDK 3.8 (hosting VST3 plug-ins)" "From the copy JUCE 9.0.5 carried (ThirdParty/vst3sdk; two files changed by JUCE, marked JUCE MODIFICATION). VST is a registered trademark of Steinberg Media Technologies GmbH." "${_tp}/vst3sdk/LICENSE.txt")
if(NOT WIN32)
    kalibre_licence("LV2 1.18.10, lilv 0.28.0, serd 0.32.10, sord 0.16.22, sratom 0.6.22 and zix 0.8.2 (hosting LV2 plug-ins)" "Unchanged (ThirdParty/lv2); LV2's descriptions of itself (its .ttl files) are still those of LV2 1.18.2." "${_tp}/lv2/lv2/COPYING" "${_tp}/lv2/lilv/COPYING" "${_tp}/lv2/serd/COPYING" "${_tp}/lv2/sord/COPYING" "${_tp}/lv2/sratom/COPYING" "${_tp}/lv2/zix/COPYING")
endif()
kalibre_licence("CLAP 1.2.9 (hosting CLAP plug-ins)" "Its headers, unchanged." "${clap_SOURCE_DIR}/LICENSE")
if(KALIBRE_ARA)
    kalibre_licence("Celemony's ARA SDK 2.3.0 (Melodyne and other ARA plug-ins)" "Its interface and host library, unchanged. Its NOTICE follows its licence." "${ara_sdk_SOURCE_DIR}/ARA_API/LICENSE.txt" "${ara_sdk_SOURCE_DIR}/NOTICE.txt")
endif()
kalibre_licence("minimp3 (reading MP3)" "Its decoder, minimp3.h, unchanged; Kalibre's KfMp3.c drives it as JUCE's MP3 reader reads." "${minimp3_SOURCE_DIR}/LICENSE")
kalibre_licence("shine (writing MP3)" "Kalibre's own MP3 encoder (Source/Framework/Mp3Encoder.*, decision 0200) is shine's, written again step for step in C++ after commit ab5e352 of https://github.com/toots/shine, so that it writes what shine wrote, byte for byte; shine itself is no longer built in. Shine's code is by Gabriel Bouvigne, Pierre Everett, Romain Beauxis and others, licensed under the GNU Library General Public License, version 2, whose section 3 lets it be used under the GNU General Public License instead: Kalibre's copy is under Kalibre's own licence, the AGPLv3. Its source is Kalibre's source." "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/shine/COPYING")
kalibre_licence("Signalsmith Stretch 1.4.0 (warping) and Signalsmith Linear 0.6.4" "Unchanged." "${signalsmith_stretch_SOURCE_DIR}/LICENSE.txt" "${_deps}/signalsmith-linear-src/LICENSE.txt")
kalibre_licence("Ableton Link 4.1.1 (playing in time with others), with asio" "Unchanged. Link is under the GNU General Public License, version 2 or later (used here under version 3, within the AGPLv3); asio under the Boost Software License." "${link_SOURCE_DIR}/LICENSE.md" "${link_SOURCE_DIR}/modules/asio-standalone/LICENSE_1_0.txt")
kalibre_licence("ysfx (playing JSFX devices), with WDL and EEL2, dr_libs and stb" "Changed by Kalibre in three places, as cmake/App.cmake shows: file_avail in @serialize says how many values are left (decision 0093), export_buffer_to_project hands its buffer to Kalibre (0094), and get_host_placement asks Kalibre which track the effect is on and where in its chain (0153). Kalibre's view of a JSFX's drawing (Source/Engine/JsfxView.cpp) follows its graphics view (plugin/components/graphics_view.cpp)." "${ysfx_SOURCE_DIR}/LICENSE" "${ysfx_SOURCE_DIR}/thirdparty/WDL/LICENSE.txt" "${ysfx_SOURCE_DIR}/thirdparty/dr_libs/LICENSE" "${ysfx_SOURCE_DIR}/thirdparty/stb/LICENSE")
kalibre_licence("Dear ImGui 1.91.9b (the family's ReaImGui tools)" "Unchanged." "${imgui_SOURCE_DIR}/LICENSE.txt")
kalibre_licence("Lua 5.4.7 (scripts and the family's tools)" "Unchanged (ThirdParty/lua)." "${CMAKE_CURRENT_SOURCE_DIR}/Resources/licences/Lua.txt")
kalibre_licence("JSON for Modern C++ 3.12.0" "Unchanged (ThirdParty/nlohmann)." "${_tp}/nlohmann/LICENSE.MIT")
kalibre_licence("Bravura's note shapes (Starting Blocks Notation)" "The outlines of Steinberg's Bravura font, in sb_glyphs.lua, under the SIL Open Font License 1.1." "${_en}/tools/starting-blocks-notation/sb_glyphs-OFL.txt")
kalibre_licence("The family's devices and tools, by Kallum Shah" "Midi Suggester, Midi Catalogue, Starting Blocks, Starting Blocks Notation, Good Idea, Orchestration Helper, DAW Battle Pass, Legato Creator, Midular, MIDI Production Center, Filter Drawer and EQ Drawer under the GNU General Public License, version 3 (below), as are ScaleView and Instant Virtual Instrument, built into Kalibre as its own copies, written again from theirs (decisions 0093, 0067 and 0199); Audio Drawer, Waveshape Drawer and Audio Gen under the GNU Affero General Public License, version 3 (Kalibre's own, at the end). Copied unchanged from their own repositories (Engines/VENDORED.md)." "${_en}/midi-suggester/LICENSE")
kalibre_licence("Kalibre, the GNU Affero General Public License, version 3" "Kalibre's own licence, and that of Audio Drawer, Waveshape Drawer and Audio Gen." "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")

file(WRITE ${KALIBRE_LICENCES} "${_kalibre_licences_text}What it includes:\n\n${_kalibre_licences_list}${_kalibre_licences_body}")
