# The app: JUCE, the CLAP SDK (hosting CLAP, decision 0021), Signalsmith
# Stretch (spectral warping, decision 0022) and, on a Mac, the ARA SDK.
# All fetched at fixed versions. To use copies already on disk, pass
# -DFETCHCONTENT_SOURCE_DIR_JUCE=... (and _CLAP, _SIGNALSMITH_STRETCH,
# _SIGNALSMITH_LINEAR, _ARA_SDK).

include(FetchContent)

FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.5
    GIT_SHALLOW    TRUE)

FetchContent_Declare(clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG        1.2.9
    GIT_SHALLOW    TRUE)

FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        1.4.0
    GIT_SHALLOW    TRUE)

FetchContent_MakeAvailable(juce)

# What JUCE's download carried that Kalibre uses itself is kept in ThirdParty/
# since 0199's layer 7 (the same files; ThirdParty/README.md): the codecs, zlib,
# the VST3 SDK and LV2's libraries. Everything built into Kalibre finds
# Kalibre's copies first (KalibreApp's include folders, below), JUCE's own
# hosting code too; JUCE's test-plug-in helper (vst3_helper) names its own
# copy by path, so it keeps it until the test plug-ins are Kalibre's (piece 4).
# LV2's libraries are still compiled by JUCE, for its LV2 hosting, until that
# goes (piece 5).
set(KALIBRE_VST3_SDK ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/vst3sdk)
set(KALIBRE_LV2 ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lv2)
set(KALIBRE_LV2_INCLUDES ${KALIBRE_LV2} ${KALIBRE_LV2}/lv2 ${KALIBRE_LV2}/serd ${KALIBRE_LV2}/sord ${KALIBRE_LV2}/sord/src
                         ${KALIBRE_LV2}/sratom ${KALIBRE_LV2}/lilv ${KALIBRE_LV2}/lilv/src)

# Kalibre's own copy of FLAC, libogg and libvorbis (0195, layer 4): the
# sources JUCE carried (ThirdParty/codecs since 0199 layer 7), built as Kalibre's library with every global name
# made "kf_..." (Source/Framework/codecs/CodecNames.h, tools/codec_names.py),
# so it and JUCE's copy can be in one program. Only the app build has them
# (the core build fetches nothing); kf::audio reads FLAC and Ogg with them.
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

add_library(KalibreCodecs STATIC
    Source/Framework/codecs/KfFlac.c
    Source/Framework/codecs/KfFlacEncoder.c
    Source/Framework/codecs/KfOgg.c
    Source/Framework/codecs/KfVorbis.cpp
    Source/Framework/codecs/KfMp3.c
    Source/Framework/codecs/KfOpus.c
    Source/Framework/codecs/KfOpusFile.c
    Source/Framework/codecs/KfZlib.c)
target_include_directories(KalibreCodecs PRIVATE Source/Framework/codecs ThirdParty/codecs ThirdParty ${minimp3_SOURCE_DIR})
target_compile_features(KalibreCodecs PRIVATE cxx_std_20)
set_target_properties(KalibreCodecs PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(KalibreCodecs PRIVATE /W0)
else()
    target_compile_options(KalibreCodecs PRIVATE -w)
endif()
target_sources(KalibreFramework PRIVATE Source/Framework/AudioCodecs.cpp Source/Framework/AudioMp3.cpp)
set_source_files_properties(Source/Framework/AudioCodecs.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Framework/codecs;${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/codecs")
set_source_files_properties(Source/Framework/AudioMp3.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Framework/codecs;${minimp3_SOURCE_DIR}")
# Zip files and zlib (0199, layer 6, piece 4): on Kalibre's own copy of the zlib JUCE
# carried (ThirdParty/zlib, codecs/KfZlib.c, its names "z_..."), the same on all three systems.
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

# Shine, a small fixed-point MP3 encoder (LGPL-2.0): MP3 export (decision 0041).
FetchContent_Declare(shine
    GIT_REPOSITORY https://github.com/toots/shine.git
    GIT_TAG        ab5e3526b64af1a2eaa43aa6f441a7312e013519)
FetchContent_GetProperties(shine)
if(NOT shine_POPULATED)
    FetchContent_Populate(shine)
endif()
file(GLOB SHINE_SOURCES ${shine_SOURCE_DIR}/src/lib/*.c)
add_library(KalibreShine STATIC ${SHINE_SOURCES})
target_include_directories(KalibreShine PUBLIC ${shine_SOURCE_DIR}/src/lib)
set_target_properties(KalibreShine PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    # GCC's __attribute__, which MSVC hasn't, made nothing (0129); /D can't define a macro with an argument.
    target_compile_options(KalibreShine PRIVATE /FI${CMAKE_CURRENT_SOURCE_DIR}/cmake/NoGccAttributes.h)
endif()

# ysfx (Apache-2.0): the JSFX engine (REAPER's EEL2) with its graphics, for the
# family's JSFX built in as devices (decision 0066). Its engine only: not its
# own plug-in, tests or tools; its graphics view (plugin/components) is
# compiled into KalibreApp below.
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
# A fourth (0199, layer 4): a file dropped goes to the JSFX's drawing with the
# pointer's place, in the same frame's message. ysfx handed it over at once,
# so a frame asked for before the pointer moved could take it with the old
# place: dropped on Transient Shuffler's row A, it went to row B now and then.
set(YSFX_GFX_VIEW ${ysfx_SOURCE_DIR}/plugin/components/graphics_view.cpp)
file(READ ${YSFX_GFX_VIEW} ysfx_gfx_view)
set(ysfx_gfx_view_fixed "${ysfx_gfx_view}")
function(kalibre_ysfx_fix from to)
    string(FIND "${ysfx_gfx_view_fixed}" "${from}" at)
    string(FIND "${ysfx_gfx_view_fixed}" "${to}" done)
    if(at EQUAL -1 AND done EQUAL -1)
        message(FATAL_ERROR "ysfx's graphics view changed: Kalibre's drop fix no longer fits")
    endif()
    # Applied once: a change whose old words are part of its new ones would
    # otherwise be made again each time the build is configured.
    if(NOT at EQUAL -1 AND done EQUAL -1)
        string(REPLACE "${from}" "${to}" fixed "${ysfx_gfx_view_fixed}")
        set(ysfx_gfx_view_fixed "${fixed}" PARENT_SCOPE)
    endif()
endfunction()
kalibre_ysfx_fix([==[        std::queue<YsfxKeyEvent> m_ysfxKeys;
]==] [==[        std::queue<YsfxKeyEvent> m_ysfxKeys;
        juce::StringArray m_droppedFiles;   // Kalibre: dropped since the last frame's message
]==])
kalibre_ysfx_fix([==[    std::lock_guard<std::mutex> lock{m_impl->m_droppedFilesMutex};
    m_impl->m_droppedFiles = files;
]==] [==[    m_impl->m_gfxInputState->m_droppedFiles = files;   // Kalibre: sent with the next frame's pointer
]==])
kalibre_ysfx_fix([==[    msg->m_input.m_ysfxKeys = std::move(m_gfxInputState->m_ysfxKeys);
]==] [==[    msg->m_input.m_ysfxKeys = std::move(m_gfxInputState->m_ysfxKeys);
    msg->m_input.m_droppedFiles = m_gfxInputState->m_droppedFiles;
    m_gfxInputState->m_droppedFiles.clear();
]==])
kalibre_ysfx_fix([==[    ysfx_gfx_update_mouse(fx, input.m_ysfxMouseMods, input.m_ysfxMouseX, input.m_ysfxMouseY, input.m_ysfxMouseButtons, input.m_ysfxWheel, input.m_ysfxHWheel);
]==] [==[    ysfx_gfx_update_mouse(fx, input.m_ysfxMouseMods, input.m_ysfxMouseX, input.m_ysfxMouseY, input.m_ysfxMouseButtons, input.m_ysfxWheel, input.m_ysfxHWheel);
    if (!input.m_droppedFiles.isEmpty()) {   // Kalibre: the files dropped, with this frame's pointer
        YsfxGraphicsView *self = (YsfxGraphicsView *)msg.m_userData;
        std::lock_guard<std::mutex> lock{self->m_impl->m_droppedFilesMutex};
        self->m_impl->m_droppedFiles = input.m_droppedFiles;
    }
]==])
if(NOT ysfx_gfx_view_fixed STREQUAL ysfx_gfx_view)
    file(WRITE ${YSFX_GFX_VIEW} "${ysfx_gfx_view_fixed}")
endif()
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
# a stand-in for ReaImGui and drawn with JUCE (decision 0068).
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

# On the Mac and Windows (decision 0129): JUCE hosts ARA through VST3 there too.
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
    juce_set_ara_sdk_path(${ara_sdk_SOURCE_DIR})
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
    Source/Engine/ParallelGraph.cpp
    Source/Engine/OwnAudioDevice.cpp
    Source/Engine/OwnMidi.cpp
    Source/Engine/AudioFiles.cpp
    Source/Engine/AraHost.cpp
    Source/Engine/AraModel.cpp
    Source/Engine/SyncDevices.cpp
    Source/App/Theme.cpp
    Source/App/Uikf.cpp
    Source/App/OwnFilePanelsWin.cpp     # Windows' own Open and Save panels (0199 layer 5); what they set, on every system
    Source/App/OwnFilePanelsLinux.cpp   # Linux's (kdialog or zenity); what they run, on every system
    Source/App/Controller.cpp
    Source/App/ReaperScripts.cpp
    Source/App/AudioEditing.cpp
    Source/App/TransientQuestion.cpp
    Source/App/Presets.cpp
    Source/App/ProjectFiles.cpp
    Source/App/NoteFixing.cpp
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
    Source/App/LowerZone.cpp
    Source/App/Browser.cpp
    Source/App/LibraryScanner.cpp
    Source/App/PreviewPlayer.cpp
    Source/App/LibraryView.cpp
    Source/App/LibraryFolders.cpp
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
# source (ThirdParty/ScaleView) is built into the tests alone, to check the copy
# against: its folder its include root, its plug-in entry point renamed so it
# doesn't meet IVI's.
target_sources(KalibreApp PRIVATE Source/Engine/ScaleViewDevice.cpp Source/Engine/ScaleViewPanel.cpp)
set(SCALEVIEW_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ScaleView/Source/PluginProcessor.cpp
                      ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ScaleView/Source/PluginEditor.cpp)

# Instant Virtual Instrument (KallumS/Instant-Virtual-Instrument, GPL-3.0), a
# built-in instrument (decision 0067): Kalibre's own copy since 0199's layer 4
# (Source/Engine/Ivi: its engine, processor and window). The family's JUCE
# source (ThirdParty/InstantVirtualInstrument) is built into the tests alone,
# to check the copy against: its own folder its include root, its plug-in name
# the one JUCE would have given it, on its files only.
file(GLOB IVI_OWN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine/Ivi/*.cpp)
target_sources(KalibreApp PRIVATE ${IVI_OWN_SOURCES} Source/Engine/InstantVirtualInstrument.cpp)
file(GLOB_RECURSE IVI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/InstantVirtualInstrument/Source/*.cpp)

if(APPLE)
    target_sources(KalibreApp PRIVATE Source/Engine/NetworkMidiMac.mm Source/App/SwipeWatchMac.mm Source/Engine/PluginApartWindowMac.mm Source/Engine/AuHost.mm Source/Engine/Lv2UiMac.mm Source/App/FilePanelsMac.mm
                                      Source/App/PluginPicturesMac.mm Source/App/KontaktDropMac.mm Source/App/MenusMac.mm Source/App/OwnFilePanelsMac.mm)
    set_source_files_properties(Source/App/MenusMac.mm Source/App/OwnFilePanelsMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(KalibreApp PRIVATE "-framework CoreMIDI" sqlite3)   # the players' own lists (0183)
    # The Video tab's film is Kalibre's own here (kf::ui::Video, 0199 layer 6): no juce_video; the tests link it, to compare.
elseif(WIN32)
    # Windows (decision 0129): the scanner's helper and crash reports of its own.
    target_sources(KalibreApp PRIVATE Source/Engine/NetworkMidiRtp.cpp Source/Engine/NetworkMidiDnsWin.cpp Source/App/SwipeWatchWin.cpp
                                      Source/App/FilePanelsOther.cpp Source/Engine/HelperProcessWin.cpp
                                      Source/App/CrashReportsWin.cpp Source/App/PluginPicturesWin.cpp Source/App/KontaktDropOther.cpp)
    target_link_libraries(KalibreApp PRIVATE dnsapi winsqlite3)   # the network MIDI session announced (0129); the players' own lists (0183)
    # A video's sound (AAC in an .mp4) read through Windows Media, as the Mac reads it through Core Audio.
    target_compile_definitions(KalibreApp PUBLIC JUCE_USE_WINDOWS_MEDIA_FORMAT=1)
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
    target_compile_definitions(KalibreApp PUBLIC JUCE_JACK=1)
endif()

# The SDKs Kalibre's own hosts are written on (0199 layer 7: Kalibre's copies, found first).
target_include_directories(KalibreApp BEFORE PUBLIC ${KALIBRE_VST3_SDK} ${KALIBRE_LV2_INCLUDES})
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
        KalibreShine
        signalsmith-stretch
        Ableton::Link
        juce::juce_osc
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PRIVATE
        juce::juce_recommended_config_flags)

target_compile_definitions(KalibreApp PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_LV2=$<IF:$<PLATFORM_ID:Windows>,0,1>   # the Mac's for the tests only (PluginManager::addFormats)
    JUCE_PLUGINHOST_LADSPA=$<IF:$<PLATFORM_ID:Linux>,1,0>
    JUCE_PLUGINHOST_ARA=$<IF:$<BOOL:${KALIBRE_ARA}>,1,0>
    KALIBRE_HOSTS_ARA=$<IF:$<BOOL:${KALIBRE_ARA}>,1,0>   # Kalibre's own hosts (0199 layer 7); JUCE's above for its, the tests' until piece 8
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    KALIBRE_BUILD=${KALIBRE_BUILD}
    KALIBRE_VERSION="Build ${KALIBRE_BUILD}")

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
    # What juce_add_gui_app and juce_add_console_app defined, while JUCE's modules are built in (until piece 9).
    target_compile_definitions(${target} PRIVATE JUCE_STANDALONE_APPLICATION=1 JUCE_IN_APP_PURCHASES=0)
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
string(REPLACE "." "," KALIBRE_RC_VERSION "${PROJECT_VERSION}.0")
add_executable(Kalibre WIN32 MACOSX_BUNDLE Source/App/Main.cpp)
kalibre_program(Kalibre)
if(APPLE)
    configure_file(Resources/Info.plist.in ${CMAKE_BINARY_DIR}/KalibreResources/Info.plist @ONLY)
    set(KALIBRE_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/AppIcon.icns)
    # JUCE's menu template for Open Recent, which JUCE's Mac menu bar loads; until the menu bar is Kalibre's (piece 7).
    set(KALIBRE_RECENT_NIB ${juce_SOURCE_DIR}/extras/Build/CMake/RecentFilesMenuTemplate.nib)
    target_sources(Kalibre PRIVATE ${KALIBRE_ICNS} ${KALIBRE_RECENT_NIB})
    set_source_files_properties(${KALIBRE_ICNS} ${KALIBRE_RECENT_NIB} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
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
target_compile_definitions(Kalibre PRIVATE
    JUCE_APPLICATION_NAME_STRING="Kalibre"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(Kalibre PRIVATE
    KalibreApp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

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
    target_sources(KalibreAppTests PRIVATE Tests/App/TestEngine.cpp Tests/App/TestWindow.cpp Tests/App/TestSurfaces.cpp Tests/App/TestBattlePass.cpp
    Tests/App/TestFiles.cpp Tests/App/TestPlugins.cpp Tests/App/TestTrackKinds.cpp Tests/App/TestContainer.cpp Tests/App/TestTools.cpp Tests/App/TestFamilyDevices.cpp
    Tests/App/TestNeutral.cpp Tests/App/TestOrchestra.cpp Tests/App/TestPatches.cpp Tests/App/TestLibrary.cpp Tests/App/TestAgents.cpp Tests/App/TestRandom.cpp Tests/App/TestDrums.cpp Tests/App/TestDrumPads.cpp Tests/App/TestNetworkMidi.cpp
    Tests/App/TestUatFound.cpp Tests/App/TestModulators.cpp Tests/App/TestClipLauncher.cpp Tests/App/TestActivityLog.cpp Tests/App/TestPictures.cpp
    Tests/App/TestApartPlugins.cpp Tests/App/TestOwnHosting.cpp Tests/App/TestOwnLadspa.cpp Tests/App/TestOwnLv2.cpp Tests/App/TestOwnDevices.cpp Tests/App/TestOwnDevicesLinux.cpp Tests/App/TestOwnDevicesWindows.cpp Tests/App/TestOwnMidi.cpp Tests/App/TestJuceGone.cpp Tests/App/TestText.cpp Tests/App/TestOwnFiles.cpp Tests/App/TestOwnThreads.cpp Tests/App/TestOwnXml.cpp Tests/App/TestOwnState.cpp Tests/App/TestOwnStreams.cpp Tests/App/TestOwnNetwork.cpp Tests/App/TestOwnLeftovers.cpp Tests/App/TestOwnTextFiles.cpp Tests/App/TestOwnImage.cpp
    Tests/App/TestOwnAudioFiles.cpp Tests/App/TestOwnDraw.cpp Tests/App/TestOwnUi.cpp Tests/App/TestOwnSystem.cpp Tests/App/TestOwnContainers.cpp Tests/App/TestOwnApp.cpp Tests/App/TestDrawnMenus.cpp Tests/App/TestOwnWindowLinux.cpp Tests/App/TestOwnWindowWin.cpp Tests/App/TestOwnFilePanels.cpp Tests/App/TestOwnFonts.cpp Tests/App/TestOwnScreens.cpp Tests/App/TestOwnShapes.cpp Tests/App/TestOwnLook.cpp
    Tests/App/TestAra.cpp Tests/App/TestOwnTestPlugins.cpp Tests/App/TestOwnSoundTypes.cpp Tests/App/TestOwnDeviceManager.cpp Tests/App/TestDeviceInstance.cpp Tests/App/TestDevicePanel.cpp Tests/App/TestResizing.cpp Tests/App/TestChannelSet.cpp Tests/App/TestGenericPanel.cpp Tests/App/TestTreeView.cpp Tests/App/TestTransform.cpp Tests/App/TestOwnParameterAttachment.cpp
    Tests/App/JuceAra.cpp Tests/App/TestAraModel.cpp)
    # Instant Virtual Instrument's original beside Kalibre's own copy (0199, layer 4).
    # HostedProcessor holds the original as a device, for the comparison: the tests' own
    # since 0199 layer 7, piece 5c (nothing in Kalibre used it any more).
    target_sources(KalibreAppTests PRIVATE Tests/App/TestIvi.cpp Tests/App/HostedProcessor.cpp ${IVI_SOURCES})
    set_source_files_properties(Tests/App/TestIvi.cpp ${IVI_SOURCES} PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/InstantVirtualInstrument/Source;${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine"
        COMPILE_DEFINITIONS "JucePlugin_Name=\"Instant Virtual Instrument\"")
    # ScaleView's original, to check Kalibre's own copy against (0199, layer 4).
    target_sources(KalibreAppTests PRIVATE ${SCALEVIEW_SOURCES})
    set_source_files_properties(${SCALEVIEW_SOURCES} Tests/App/TestFamilyDevices.cpp PROPERTIES
        INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ScaleView/Source
        COMPILE_DEFINITIONS "JucePlugin_Name=\"ScaleView\";createPluginFilter=scaleViewPluginFilter")
    target_include_directories(KalibreAppTests PRIVATE Tests)
    # The JUCE half (0199 layer 7, piece 8, step e): out of the app, kept only for the
    # tests that still ask JUCE what it does, until JUCE's download goes (piece 9).
    target_sources(KalibreAppTests PRIVATE Tests/App/JuceSide/JuceLook.cpp Tests/App/JuceSide/DrawJuce.cpp Tests/App/JuceSide/UiJuce.cpp
        Tests/App/JuceSide/PluginPicturesJuce.cpp Tests/App/JuceSide/MessageLoop.cpp Tests/App/JuceSide/MainComponent.cpp)
    target_include_directories(KalibreAppTests PRIVATE Tests/App/JuceSide)
    # ysfx's own JUCE view of a JSFX's drawing, to compare Kalibre's own with (0199
    # layer 7, piece 6, step 9): the tests' until piece 8, with Kalibre's drop fix.
    target_sources(KalibreAppTests PRIVATE ${ysfx_SOURCE_DIR}/plugin/components/graphics_view.cpp
        ${ysfx_SOURCE_DIR}/plugin/utility/async_updater.cpp ${ysfx_SOURCE_DIR}/plugin/utility/rt_semaphore.cpp)
    if(APPLE)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestKontaktDropMac.mm Tests/App/TestOwnWindowMac.mm Tests/App/TestNativeCutMac.mm Tests/App/TestOwnLeftoversMac.mm Tests/App/TestUatMac.mm Tests/App/TestOwnClipboardMac.mm)
        set_source_files_properties(Tests/App/TestKontaktDropMac.mm Tests/App/TestOwnWindowMac.mm Tests/App/TestNativeCutMac.mm Tests/App/TestOwnLeftoversMac.mm Tests/App/TestUatMac.mm Tests/App/TestOwnClipboardMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
        target_link_libraries(KalibreAppTests PRIVATE juce::juce_video)   # JUCE's VideoComponent, to compare the Video tab's film with (0199 layer 6)
    endif()
    if(WIN32)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestCrashWin.cpp Tests/App/TestOwnLeftoversWin.cpp)
        target_link_libraries(KalibreAppTests PRIVATE juce::juce_video)   # JUCE's VideoComponent, to compare the Video tab's film with (0199 layer 7, piece 6)
        target_link_libraries(KalibreAppTests PRIVATE dbghelp)
    endif()
    target_compile_definitions(KalibreAppTests PRIVATE JUCE_STANDALONE_APPLICATION=1 KALIBRE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(KalibreAppTests PRIVATE KalibreApp juce::juce_recommended_config_flags)
    add_test(NAME App COMMAND KalibreAppTests)

    add_executable(KalibreRender tools/RenderWindow.cpp)
    kalibre_program(KalibreRender)
    target_compile_definitions(KalibreRender PRIVATE JUCE_STANDALONE_APPLICATION=1 KALIBRE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(KalibreRender PRIVATE KalibreApp juce::juce_recommended_config_flags)

    # How fast Kalibre is, measured the same way on every build (decision 0191,
    # docs/framework/benchmark.md). Run on CI from the Release builds.
    add_executable(KalibreBench tools/Bench.cpp)
    kalibre_program(KalibreBench)
    target_compile_definitions(KalibreBench PRIVATE JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(KalibreBench PRIVATE KalibreApp juce::juce_recommended_config_flags)

    # A plug-in for the tests only (0192, layer 6): Kalibre's own VST3 and AU
    # hosting is proved against JUCE's by loading it both ways. Never installed:
    # the tests load it from here.
    set(KALIBRE_TEST_PLUGIN_FORMATS VST3)
    if(APPLE)
        list(APPEND KALIBRE_TEST_PLUGIN_FORMATS AU)
    endif()
    set(KALIBRE_ARA_TEST_PLUGIN_FORMATS ${KALIBRE_TEST_PLUGIN_FORMATS})   # no LV2: ARA's isn't
    if(NOT WIN32)   # Kalibre's own LV2 hosting held against JUCE's (0199 layer 4)
        list(APPEND KALIBRE_TEST_PLUGIN_FORMATS LV2)
    endif()
    juce_add_plugin(KalibreTestPlugin
        PRODUCT_NAME "Kalibre Test Plugin"
        COMPANY_NAME "Kalibre"
        BUNDLE_ID "com.kallumshah.kalibre.testplugin"
        PLUGIN_MANUFACTURER_CODE Klbr
        PLUGIN_CODE KTst
        LV2URI "urn:kalibre:testplugin"
        FORMATS ${KALIBRE_TEST_PLUGIN_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(KalibreTestPlugin PRIVATE Tests/Plugin/TestPlugin.cpp)
    target_compile_definitions(KalibreTestPlugin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(KalibreTestPlugin PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
    add_dependencies(KalibreAppTests KalibreTestPlugin_VST3)
    if(NOT WIN32)
        add_dependencies(KalibreAppTests KalibreTestPlugin_LV2)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestOwnTestPluginsLv2.cpp)
        target_compile_definitions(KalibreAppTests PRIVATE
            KALIBRE_JUCE_MADE_TEST_LV2="$<GENEX_EVAL:$<TARGET_PROPERTY:KalibreTestPlugin_LV2,JUCE_PLUGIN_ARTEFACT_FILE>>"
            KALIBRE_TEST_LV2="${CMAKE_BINARY_DIR}/test-plugins/LV2/Kalibre Test Plugin.lv2")
    endif()
    target_compile_definitions(KalibreAppTests PRIVATE
        KALIBRE_JUCE_MADE_TEST_VST3="$<GENEX_EVAL:$<TARGET_PROPERTY:KalibreTestPlugin_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

    # Kalibre Test Plugin again, written on the formats' own interfaces with no JUCE
    # (0199 layer 7, piece 4; Tests/Plugin/Own, docs/framework/test-plugins.md): built
    # beside JUCE's, and held to it by Tests/App/TestOwnTestPlugins.cpp.
    set(KALIBRE_OWN_PLUGINS ${CMAKE_BINARY_DIR}/test-plugins)
    set(KALIBRE_VST3_SDK_SOURCES
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/funknown.cpp
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/coreiids.cpp
        ${KALIBRE_VST3_SDK}/pluginterfaces/base/ustring.cpp
        ${KALIBRE_VST3_SDK}/public.sdk/source/vst/vstinitiids.cpp)
    # Their version is the build's, as JUCE's made ones' (Build 894: "894.0.0"), in their code,
    # Info.plists and moduleinfo.json (made from Tests/Plugin/Own's, @KT_VERSION@ filled in).
    set(KT_VERSION ${PROJECT_VERSION})
    math(EXPR KT_VERSION_INT "${PROJECT_VERSION_MAJOR} * 65536 + ${PROJECT_VERSION_MINOR} * 256 + ${PROJECT_VERSION_PATCH}")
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
    endif()
    if(APPLE)   # the Audio Unit, on Apple's Audio Unit SDK
        set(KALIBRE_AUSDK ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/AudioUnitSDK)
        set(KALIBRE_OWN_AU "${KALIBRE_OWN_PLUGINS}/AU/Kalibre Test Plugin.component")
        add_library(KalibreOwnTestPluginAU MODULE Tests/Plugin/Own/Au.mm Tests/Plugin/Own/Later.cpp
            ${KALIBRE_AUSDK}/AudioUnitSDK/AUBase.cpp ${KALIBRE_AUSDK}/AudioUnitSDK/AUBuffer.cpp
            ${KALIBRE_AUSDK}/AudioUnitSDK/AUBufferAllocator.cpp ${KALIBRE_AUSDK}/AudioUnitSDK/AUInputElement.cpp
            ${KALIBRE_AUSDK}/AudioUnitSDK/AUMIDIBase.cpp ${KALIBRE_AUSDK}/AudioUnitSDK/AUOutputElement.cpp
            ${KALIBRE_AUSDK}/AudioUnitSDK/AUPlugInDispatch.cpp ${KALIBRE_AUSDK}/AudioUnitSDK/AUScopeElement.cpp
            ${KALIBRE_AUSDK}/AudioUnitSDK/ComponentBase.cpp ${KALIBRE_AUSDK}/AudioUnitSDK/MusicDeviceBase.cpp)
        kalibre_own_test_plugin(KalibreOwnTestPluginAU)
        target_include_directories(KalibreOwnTestPluginAU PRIVATE ${KALIBRE_AUSDK})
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
        add_dependencies(KalibreAppTests KalibreTestPlugin_AU)
        target_sources(KalibreAppTests PRIVATE Tests/App/TestOwnTestPluginsAu.mm)
        set_source_files_properties(Tests/App/TestOwnTestPluginsAu.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
        target_link_libraries(KalibreAppTests PRIVATE "-framework CoreMIDI")
        target_compile_definitions(KalibreAppTests PRIVATE
            KALIBRE_JUCE_MADE_TEST_AU="$<GENEX_EVAL:$<TARGET_PROPERTY:KalibreTestPlugin_AU,JUCE_PLUGIN_ARTEFACT_FILE>>"
            KALIBRE_TEST_AU="${KALIBRE_OWN_AU}")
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

    # A LADSPA library for the tests only (0199, layer 4), on the standard's own
    # interface: Kalibre's own LADSPA hosting held against JUCE's (Linux) and
    # JUCE's rules (the Mac). Never installed.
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
        juce_add_plugin(KalibreAraTestPlugin
            PRODUCT_NAME "Kalibre ARA Test Plugin"
            COMPANY_NAME "Kalibre"
            BUNDLE_ID "com.kallumshah.kalibre.aratestplugin"
            COMPANY_WEBSITE "https://github.com/KallumS/Kalibre"
            PLUGIN_MANUFACTURER_CODE Klbr
            PLUGIN_CODE KAra
            FORMATS ${KALIBRE_ARA_TEST_PLUGIN_FORMATS}
            IS_SYNTH FALSE
            NEEDS_MIDI_INPUT FALSE
            NEEDS_MIDI_OUTPUT FALSE
            IS_ARA_EFFECT TRUE
            COPY_PLUGIN_AFTER_BUILD FALSE)
        target_sources(KalibreAraTestPlugin PRIVATE Tests/Plugin/AraTestPlugin.cpp)
        target_compile_definitions(KalibreAraTestPlugin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
        target_link_libraries(KalibreAraTestPlugin PRIVATE juce::juce_audio_utils
            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
        add_dependencies(KalibreAppTests KalibreAraTestPlugin_VST3)
        target_compile_definitions(KalibreAppTests PRIVATE
            KALIBRE_JUCE_MADE_ARA_TEST_VST3="$<GENEX_EVAL:$<TARGET_PROPERTY:KalibreAraTestPlugin_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")

        # The same again on VST3's own interfaces and ARA's own library (0199 layer 7,
        # piece 4), held to JUCE's by TestOwnTestPlugins.cpp and TestAra.cpp; the ARA
        # tests use it.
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
