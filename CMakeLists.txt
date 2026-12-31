cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)   # CMAKE_MSVC_RUNTIME_LIBRARY

# Kalibre's version (decision 0234): raised here, and only here. The last number goes up with each
# update unless the musician says otherwise; the other two only when they say so. Its release's tag
# is the same with a v (v1.0.0). The 1.0.0 to 1.9.0 of November 2026 were an earlier numbering.
set(KALIBRE_VERSION_NUMBER 1.1.12)

# Which build of it this is (0151): CI's run number, as the Actions list numbers its runs. Nothing to
# raise by hand. A build made on a computer of its own is 0.
if(DEFINED ENV{KALIBRE_BUILD} AND NOT "$ENV{KALIBRE_BUILD}" STREQUAL "")
    set(KALIBRE_BUILD_DEFAULT "$ENV{KALIBRE_BUILD}")
else()
    set(KALIBRE_BUILD_DEFAULT 0)
endif()
set(KALIBRE_BUILD "${KALIBRE_BUILD_DEFAULT}" CACHE STRING "This build's number: CI's run number")
if(NOT KALIBRE_BUILD MATCHES "^[0-9]+$")
    message(FATAL_ERROR "KALIBRE_BUILD is a whole number (the build's), not \"${KALIBRE_BUILD}\"")
endif()

project(Kalibre VERSION ${KALIBRE_VERSION_NUMBER} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE)
    # Apple silicon only (decision 0001). macOS 12 is the oldest JUCE 9 and
    # the plug-in SDKs all support for hosting.
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Apple silicon")
endif()

if(MSVC)
    # The C++ runtime inside Kalibre.exe, so nothing else needs installing on Windows.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # Windows (decision 0129): sources are UTF-8, some files are big;
    # Windows' min and max macros kept out of std::min and std::max.
    add_compile_options(/utf-8 /bigobj /Zc:__cplusplus /Zi)
    # Function names for crash reports and the tests' report (a .pdb beside each program), optimised as before.
    add_link_options(/DEBUG /OPT:REF /OPT:ICF)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
endif()

option(KALIBRE_BUILD_APP   "Build the app (downloads the plug-in SDKs and the libraries in cmake/App.cmake)" ON)
option(KALIBRE_BUILD_TESTS "Build the tests" ON)

#==============================================================================
# Lua 5.4, vendored: user scripts (decision 0019).
#==============================================================================
file(GLOB LUA_SOURCES ThirdParty/lua/*.c)
list(REMOVE_ITEM LUA_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lua/lua.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lua/luac.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lua/onelua.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lua/ltests.c)
# Built as C++ (decision 0068): an error in a script unwinds through C++ (the
# Lua tools' ImGui windows) as an exception, cleanly, instead of a longjmp.
set_source_files_properties(${LUA_SOURCES} PROPERTIES LANGUAGE CXX)
add_library(KalibreLua STATIC ${LUA_SOURCES})
target_include_directories(KalibreLua PUBLIC ThirdParty/lua)
set_target_properties(KalibreLua PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(APPLE)
    target_compile_definitions(KalibreLua PRIVATE LUA_USE_MACOSX)
elseif(UNIX)
    target_compile_definitions(KalibreLua PRIVATE LUA_USE_LINUX)
endif()

#==============================================================================
# The core: the project, its edits, time, harmony, patterns, playback lists,
# modulators, capture and scripting. No JUCE (decision 0002): it builds and
# tests in seconds.
#==============================================================================
# The family's Lua engines (Engines/, decision 0062), embedded so the app needs
# nothing beside itself: a generated table of { name, bytes }.
file(GLOB_RECURSE KALIBRE_LUA_ENGINES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Engines/*.lua ${CMAKE_CURRENT_SOURCE_DIR}/Engines/*.jsfx
     ${CMAKE_CURRENT_SOURCE_DIR}/Engines/*.jsfx-inc ${CMAKE_CURRENT_SOURCE_DIR}/Engines/jsfx/Data/*)
set(EMBEDDED_LUA_CPP ${CMAKE_CURRENT_BINARY_DIR}/EmbeddedLua.cpp)
add_custom_command(
    OUTPUT ${EMBEDDED_LUA_CPP}
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Engines -DOUT=${EMBEDDED_LUA_CPP}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedLua.cmake
    DEPENDS ${KALIBRE_LUA_ENGINES} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedLua.cmake
    COMMENT "Embedding the Lua engines")

add_library(KalibreCore STATIC
    Source/Core/TempoMap.cpp
    Source/Core/Model.cpp
    Source/Core/Edit.cpp
    Source/Core/Roll.cpp
    Source/Core/Patterns.cpp
    Source/Core/ChordFinder.cpp
    Source/Core/Harmony.cpp
    Source/Core/NoteHearing.cpp
    Source/Core/NoteMoving.cpp
    Source/Core/Playback.cpp
    Source/Core/Modulation.cpp
    Source/Core/Capture.cpp
    Source/Core/ProjectFile.cpp
    Source/Core/Notation.cpp
    Source/Core/ActivityLog.cpp
    Source/Core/MusicXml.cpp
    Source/Core/Xml.cpp
    Source/Core/Comp.cpp
    Source/Core/MidiLearn.cpp
    Source/Core/Loudness.cpp
    Source/Core/Sync.cpp
    Source/Core/ControlSettings.cpp
    Source/Core/Mackie.cpp
    Source/Core/AudioTools.cpp
    Source/Core/Song.cpp
    Source/Core/Surround.cpp
    Source/Core/ProjectTools.cpp
    Source/Core/Hui.cpp
    Source/Core/Mpe.cpp
    Source/Core/Controllers.cpp
    Source/Core/AutoCc.cpp
    Source/Core/Ideas.cpp
    Source/Core/Articulations.cpp
    Source/Core/NoteSelect.cpp
    Source/Core/StepInput.cpp
    Source/Core/NoteSplit.cpp
    Source/Core/NoteFixer.cpp
    Source/Core/WorkClock.cpp
    Source/Core/DawProject.cpp
    Source/Core/Toolbox.cpp
    Source/Core/Trombolese.cpp
    Source/Core/Library.cpp
    Source/Core/Mcp.cpp
    Source/Core/RandomSong.cpp
    Source/Core/TrackNames.cpp
    Source/Core/Predict.cpp
    Source/Core/DrumKit.cpp
    Source/Core/DrumPads.cpp
    Source/Core/ClipLauncher.cpp
    Source/Core/FxTracks.cpp
    Source/Core/PlayedChords.cpp
    Source/Core/ByLength.cpp
    Source/Core/ContextQuantise.cpp
    Source/Core/RtpMidi.cpp
    Source/Core/DrumSounds.cpp
    Source/Core/NoteTools.cpp
    Source/Core/Chords.cpp
    Source/Core/Dynamics.cpp
    Source/Core/Runs.cpp
    Source/Core/TrackPresets.cpp
    Source/Core/LibraryDb.cpp
    Source/Core/Players.cpp
    Source/Core/Patches.cpp
    Source/Core/PatchMaps.cpp
    Source/Core/Browse.cpp
    Source/Core/Galaxy.cpp
    ${EMBEDDED_LUA_CPP}
    Source/Script/LuaHost.cpp)
target_include_directories(KalibreCore PUBLIC Source/Core Source/Script ThirdParty)
target_link_libraries(KalibreCore PUBLIC KalibreLua)
set_target_properties(KalibreCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(KalibreCore PRIVATE -Wall -Wextra)
endif()

# Kalibre's own framework, the parts with no JUCE (decision 0191; docs/framework/).
find_package(Threads REQUIRED)
add_library(KalibreFramework STATIC
    Source/Framework/Alsa.cpp
    Source/Framework/AlsaMidi.cpp
    Source/Framework/Apart.cpp
    Source/Framework/AudioFormats.cpp
    Source/Framework/AudioWriting.cpp
    Source/Framework/Mp3Encoder.cpp
    Source/Framework/Mp3Hearing.cpp
    Source/Framework/AudioSystem.cpp
    Source/Framework/DeviceManager.cpp
    Source/Framework/Base64.cpp
    Source/Framework/Clock.cpp
    Source/Framework/CoreAudio.cpp
    Source/Framework/CoreMidi.cpp
    Source/Framework/Events.cpp
    Source/Framework/ChannelSet.cpp
    Source/Framework/MidiBuffer.cpp
    Source/Framework/MidiFile.cpp
    Source/Framework/MidiMessage.cpp
    Source/Framework/AudioBuffer.cpp
    Source/Framework/Dsp.cpp
    Source/Framework/Resampler.cpp
    Source/Framework/PluginDescription.cpp
    Source/Framework/PluginList.cpp
    Source/Framework/Plugin.cpp
    Source/Framework/Parameter.cpp
    Source/Framework/ParameterAttachment.cpp
    Source/Framework/Files.cpp
    Source/Framework/Graph.cpp
    Source/Framework/Jack.cpp
    Source/Framework/Json.cpp
    Source/Framework/Locks.cpp
    Source/Framework/Text.cpp
    Source/Framework/Streams.cpp
    Source/Framework/Sockets.cpp
    Source/Framework/Osc.cpp
    Source/Framework/Programs.cpp
    Source/Framework/Url.cpp
    Source/Framework/System.cpp
    Source/Framework/Threads.cpp
    Source/Framework/Tree.cpp
    Source/Framework/Messages.cpp
    Source/Framework/App.cpp
    Source/Framework/Properties.cpp
    Source/Framework/Wasapi.cpp
    Source/Framework/WinMidi.cpp
    Source/Framework/XmlElement.cpp
    Source/Framework/Draw.cpp
    Source/Framework/Gpu.cpp
    Source/Framework/GpuView.cpp
    Source/Framework/Ui.cpp
    Source/Framework/Motion.cpp
    Source/Framework/Declared.cpp
    Source/Framework/Menu.cpp
    Source/Framework/Question.cpp
    Source/Framework/Controls.cpp
    Source/Framework/TextBox.cpp
    Source/Framework/Window.cpp Source/Framework/QuestionView.cpp Source/Framework/DrawnMenu.cpp Source/Framework/MenuBar.cpp
    Source/Framework/FileBrowser.cpp Source/Framework/Resizing.cpp Source/Framework/TreeView.cpp
    Source/Framework/Screens.cpp Source/Framework/Shape.cpp Source/Framework/Clipboard.cpp)
target_include_directories(KalibreFramework PUBLIC Source/Framework ThirdParty)
target_link_libraries(KalibreFramework PUBLIC Threads::Threads)
# kf::audio::Buffer's sums never fuse a multiply and an add, as JUCE's SSE doesn't (0199 layer 3).
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(Source/Framework/AudioBuffer.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
if(APPLE)
    target_link_libraries(KalibreFramework PUBLIC "-framework CoreAudio" "-framework CoreMIDI" "-framework CoreFoundation"
                                             "-framework Foundation" "-framework AppKit" objc   # Files.cpp: the Trash, Reveal
                                             "-framework AudioToolbox"    # AudioSystem.cpp: Core Audio's decoders
                                             "-framework Accelerate")     # AudioBuffer.cpp: the Mac's vector maths, as JUCE's
    # kf::gpu's Metal renderer (stage 5, 0196). Compiled as C++ by its .mm, as the
    # app's own are: enable_language(OBJCXX) changed how the test plug-ins built
    # and they crashed ("own hosting: parameters ...").
    target_sources(KalibreFramework PRIVATE Source/Framework/GpuMetal.mm)
    set_source_files_properties(Source/Framework/GpuMetal.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    # Kalibre's own window on the Mac (0197 layer 6): Core Graphics, Core Text and AppKit.
    target_sources(KalibreFramework PRIVATE Source/Framework/DrawMac.mm Source/Framework/WindowMac.mm Source/Framework/NativeChildMac.mm
                                             Source/Framework/ScreensMac.mm Source/Framework/ClipboardMac.mm)
    set_source_files_properties(Source/Framework/WindowMac.mm Source/Framework/NativeChildMac.mm Source/Framework/ClipboardMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(KalibreFramework PUBLIC "-framework CoreGraphics" "-framework CoreText")
    # The Video tab's film (kf::ui::Video, 0199 layer 6): AVFoundation, as JUCE's VideoComponent.
    target_sources(KalibreFramework PRIVATE Source/Framework/VideoMac.mm)
    # Kalibre's own application and message loop (kf::app, 0199 layer 7, piece 7): NSApplication's.
    target_sources(KalibreFramework PRIVATE Source/Framework/AppMac.mm)
    set_source_files_properties(Source/Framework/AppMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    # The Audio tab's Bluetooth MIDI pairing window (0199 layer 7, piece 5b), CoreAudioKit's.
    target_sources(KalibreFramework PRIVATE Source/Framework/BluetoothMidiMac.mm)
    set_source_files_properties(Source/Framework/BluetoothMidiMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(KalibreFramework PUBLIC "-framework CoreAudioKit")
    set_source_files_properties(Source/Framework/VideoMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(KalibreFramework PUBLIC "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
    target_link_libraries(KalibreFramework PUBLIC "-framework Metal")
    # kf::gpu's OpenGL renderer (layer 5), Linux's own, built here too for its tests.
    target_sources(KalibreFramework PRIVATE Source/Framework/GpuOpenGL.cpp)
    target_link_libraries(KalibreFramework PUBLIC "-framework OpenGL")
endif()
if(NOT APPLE)
    target_sources(KalibreFramework PRIVATE Source/Framework/BluetoothMidi.cpp)
endif()
if(WIN32)
    target_sources(KalibreFramework PRIVATE Source/Framework/AppWin.cpp)   # kf::app: the hidden window and the message pump
    # The Video tab's film (kf::ui::Video, 0199 layer 7, piece 6): Media Foundation's media
    # engine, opened when it's first wanted (mfplat isn't linked); its frames through WIC.
    target_sources(KalibreFramework PRIVATE Source/Framework/VideoWin.cpp)
    target_link_libraries(KalibreFramework PRIVATE mfuuid windowscodecs ole32 oleaut32)
elseif(NOT APPLE)
    target_sources(KalibreFramework PRIVATE Source/Framework/AppLinux.cpp)   # kf::app: the poll loop
    # No film of Kalibre's own (kf::ui::Video): Linux has none, as JUCE has none.
    target_sources(KalibreFramework PRIVATE Source/Framework/VideoNone.cpp)
endif()
if(NOT APPLE AND NOT WIN32)
    # A plug-in's window's home (kf::ui::NativeChild, 0199 layer 4): X11's, or none without its headers.
    target_sources(KalibreFramework PRIVATE Source/Framework/NativeChildLinux.cpp)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # kf::gpu's OpenGL 3.3 renderer (stage 5, layer 5, 0196): EGL and OpenGL opened when it starts.
    target_sources(KalibreFramework PRIVATE Source/Framework/GpuOpenGL.cpp)
    target_link_libraries(KalibreFramework PUBLIC ${CMAKE_DL_LIBS})
    # Kalibre's own window on Linux (0197 layer 6): X11, Cairo and Pango, when
    # their headers are there (libx11-dev libxext-dev libcairo2-dev libpango1.0-dev);
    # X's SHAPE extension cuts a plug-in's window to what shows (0199 layer 7, piece 6).
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(KF_OWN_WINDOW IMPORTED_TARGET pangocairo cairo-xlib x11 xext)
    endif()
    if(KF_OWN_WINDOW_FOUND)
        target_sources(KalibreFramework PRIVATE Source/Framework/DrawLinux.cpp Source/Framework/WindowLinux.cpp)
        target_link_libraries(KalibreFramework PUBLIC PkgConfig::KF_OWN_WINDOW)
        target_compile_definitions(KalibreFramework PUBLIC KF_HAS_OWN_WINDOW_LINUX=1)
        # Words measured as JUCE measured them: HarfBuzz itself on the font file Pango chose,
        # at JUCE's step (DrawLinux.cpp's exactly); libpango1.0-dev brings these.
        pkg_check_modules(KF_HARFBUZZ IMPORTED_TARGET harfbuzz pangoft2 fontconfig)
        if(KF_HARFBUZZ_FOUND)
            target_link_libraries(KalibreFramework PUBLIC PkgConfig::KF_HARFBUZZ)
            target_compile_definitions(KalibreFramework PUBLIC KF_HAS_HARFBUZZ=1)
        endif()
        # The screens as JUCE found them (XRandR's outputs, kf::ui::screens), when its headers are there (libxrandr-dev).
        pkg_check_modules(KF_XRANDR IMPORTED_TARGET xrandr)
        if(KF_XRANDR_FOUND)
            target_link_libraries(KalibreFramework PUBLIC PkgConfig::KF_XRANDR)
            target_compile_definitions(KalibreFramework PUBLIC KF_HAS_XRANDR=1)
        endif()
    endif()
endif()
if(WIN32)
    # kf::gpu's Direct3D 11 renderer (stage 5, layer 4, 0196); its shaders compiled when it starts.
    target_sources(KalibreFramework PRIVATE Source/Framework/GpuD3D11.cpp)
    target_link_libraries(KalibreFramework PUBLIC d3d11 d3dcompiler)
    # Kalibre's own window on Windows (0197 layer 6): Win32, Direct2D and DirectWrite.
    # Its screen reader through UI Automation; typing through IMM32; files through OLE.
    target_sources(KalibreFramework PRIVATE Source/Framework/DrawWin.cpp Source/Framework/WindowWin.cpp Source/Framework/AccessWin.cpp
                                             Source/Framework/NativeChildWin.cpp)
    target_link_libraries(KalibreFramework PUBLIC d2d1 dwrite windowscodecs user32 gdi32 imm32 ole32 oleaut32 shell32 uiautomationcore)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # ALSA when its headers are there (libasound2-dev); JACK is loaded when needed (dlopen).
    find_package(ALSA)
    if(ALSA_FOUND)
        target_link_libraries(KalibreFramework PUBLIC ALSA::ALSA)
        target_compile_definitions(KalibreFramework PUBLIC KF_HAS_ALSA=1)
    endif()
    target_link_libraries(KalibreFramework PUBLIC ${CMAKE_DL_LIBS})
endif()
if(WIN32)
    target_link_libraries(KalibreFramework PUBLIC ws2_32)   # kf's sockets (0199 layer 6), as JUCE's
    target_link_libraries(KalibreFramework PUBLIC ole32 avrt winmm shell32 advapi32)   # advapi32: kf::system's processor name on Arm; Windows Media's Wmvcore.dll is loaded when needed
endif()
set_target_properties(KalibreFramework PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(KalibreFramework PRIVATE -Wall -Wextra)
endif()

if(KALIBRE_BUILD_TESTS)
    enable_testing()
    add_executable(KalibreTests
        Tests/TestMain.cpp
        Tests/Framework/TestApart.cpp
        Tests/Framework/TestAudioFormats.cpp
        Tests/Framework/TestEvents.cpp
        Tests/Framework/TestMidiBuffer.cpp
        Tests/Framework/TestMidiMessage.cpp
        Tests/Framework/TestMidiPerNote.cpp
        Tests/Framework/TestAudioBuffer.cpp
        Tests/Framework/TestGain.cpp
        Tests/Framework/TestParameter.cpp
        Tests/Framework/TestFiles.cpp
        Tests/Framework/TestGraph.cpp
        Tests/Framework/TestGpu.cpp
        Tests/Framework/TestText.cpp
        Tests/Framework/TestThreads.cpp
        Tests/Framework/TestUi.cpp
        Tests/Framework/TestDeclared.cpp
        Tests/Framework/TestWindow.cpp
        Tests/Framework/TestXml.cpp
        Tests/TestTempo.cpp
        Tests/TestActivityLog.cpp
        Tests/TestEdit.cpp
        Tests/TestRoll.cpp
        Tests/TestPatterns.cpp
        Tests/TestDetection.cpp
        Tests/TestHarmony.cpp
        Tests/TestPlayback.cpp
        Tests/TestModulation.cpp
        Tests/TestCapture.cpp
        Tests/TestFile.cpp
        Tests/TestNotation.cpp
        Tests/TestMusicXml.cpp
        Tests/TestNoteTools.cpp
        Tests/TestChords.cpp
        Tests/TestHeldNotes.cpp
        Tests/TestDynamics.cpp
        Tests/TestRuns.cpp
        Tests/TestTrackPresets.cpp
        Tests/TestScript.cpp
        Tests/TestComp.cpp
        Tests/TestMidiLearn.cpp
        Tests/TestLoudness.cpp
        Tests/TestSync.cpp
        Tests/TestMackie.cpp
        Tests/TestAudioTools.cpp
        Tests/TestSong.cpp
        Tests/TestSurround.cpp
        Tests/TestProjectTools.cpp
        Tests/TestHui.cpp
        Tests/TestMpe.cpp
        Tests/TestAutoCc.cpp
        Tests/TestIdeas.cpp
        Tests/TestArticulations.cpp
        Tests/TestPlayers.cpp
        Tests/TestPatches.cpp
        Tests/TestPatchMaps.cpp
        Tests/TestBrowse.cpp
        Tests/TestGalaxy.cpp
        Tests/TestNoteSelect.cpp
        Tests/TestStepInput.cpp
        Tests/TestNoteSplit.cpp
        Tests/TestNoteFixer.cpp
        Tests/TestWorkClock.cpp
        Tests/TestDawProject.cpp
        Tests/TestToolbox.cpp
        Tests/TestTrombolese.cpp
        Tests/TestLibrary.cpp
        Tests/TestMcp.cpp
        Tests/TestRandomSong.cpp
        Tests/TestTrackNames.cpp
        Tests/TestPredict.cpp
        Tests/TestDrumKit.cpp
        Tests/TestDrumPads.cpp
        Tests/TestClipLauncher.cpp
        Tests/TestFxTracks.cpp
        Tests/TestPlayedChords.cpp
        Tests/TestByLength.cpp
        Tests/TestContextQuantise.cpp
        Tests/TestNoteNames.cpp
        Tests/TestDrumSounds.cpp
        Tests/TestPlatform.cpp
        Tests/TestRtpMidi.cpp)
    target_link_libraries(KalibreTests PRIVATE KalibreCore KalibreFramework)
    target_include_directories(KalibreTests PRIVATE Tests)
    target_compile_definitions(KalibreTests PRIVATE KALIBRE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME Core COMMAND KalibreTests)
endif()

if(NOT KALIBRE_BUILD_APP)
    return()
endif()

include(cmake/App.cmake)
