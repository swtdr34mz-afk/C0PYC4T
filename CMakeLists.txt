# C0PYC4T (SWTD AUDIO) - the synth profiler: the plugin (VST3, AU on the Mac, LV2 on Linux) and the app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DC0PYC4T_JUCE_DIR=/path/to/JUCE). The version is the number in VERSION.
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
# Windows: build the MSVC runtime into the plugin (no MSVCP140.dll needed). Must be set before project(),
# and MSVC is not known yet there, so check WIN32. Otherwise hosts with an older runtime DLL fail to scan it.
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" C0PYC4T_VERSION LIMIT_COUNT 1)
string(STRIP "${C0PYC4T_VERSION}" C0PYC4T_VERSION)
project(C0PYC4T VERSION ${C0PYC4T_VERSION} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(C0PYC4T_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(C0PYC4T_JUCE_DIR)
    add_subdirectory(${C0PYC4T_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# C0PYC4T_LOCAL_TEST: the VST3 alone, without ALSA, JACK or the X extensions (a build machine without them)
set(C0PYC4T_FORMATS VST3 Standalone)
if(C0PYC4T_LOCAL_TEST)
    set(C0PYC4T_FORMATS VST3)
endif()
if(APPLE)
    list(APPEND C0PYC4T_FORMATS AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT C0PYC4T_LOCAL_TEST)
    list(APPEND C0PYC4T_FORMATS LV2)
endif()

juce_add_plugin(Copycat
    PRODUCT_NAME "C0PYC4T"
    COMPANY_NAME "SWTD AUDIO"
    BUNDLE_ID "com.swtdaudio.c0pyc4t"
    LV2URI "https://github.com/swtdr34mz-afk/C0PYC4T"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE Cpy4
    FORMATS ${C0PYC4T_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer Tools
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "C0PYC4T records your hardware synth from the audio input to measure it.")

juce_add_binary_data(CopycatData SOURCES
    fonts/FiraSans-SemiBold.ttf
    fonts/FiraSans-Bold.ttf
    fonts/BarlowCondensed-Bold.ttf)

set(C0PYC4T_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/Package.cpp
    src/ui/Panel.cpp
    src/ui/Flow.cpp
    src/ui/Render.cpp
    core/Copycat.cpp
    core/Panels.cpp
    core/Twin.cpp
    swtd-remote/SwtdRemote.cpp)
target_sources(Copycat PRIVATE ${C0PYC4T_SOURCES})
target_include_directories(Copycat PRIVATE core src swtd-remote)

set(C0PYC4T_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(C0PYC4T_LOCAL_TEST)
    list(APPEND C0PYC4T_DEFS JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0)
endif()
target_compile_definitions(Copycat PUBLIC ${C0PYC4T_DEFS})

# (the panel is GUI code: GCC needs ages to optimise it at -O3; -O2 is plenty for it, the pictures are made on all cores)
target_link_libraries(Copycat PRIVATE
    CopycatData
    juce::juce_audio_utils
    juce::juce_audio_formats
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(Copycat PUBLIC juce::juce_recommended_lto_flags)
endif()

# a picture of the editor and the processor's self test, without a window (tools/snapshot.cpp): -DC0PYC4T_SNAPSHOT=ON
option(C0PYC4T_SNAPSHOT "build CopycatShot, the editor's picture and the self test" OFF)
if(C0PYC4T_SNAPSHOT)
    juce_add_console_app(CopycatShot PRODUCT_NAME "CopycatShot")
    target_sources(CopycatShot PRIVATE tools/snapshot.cpp ${C0PYC4T_SOURCES})
    target_include_directories(CopycatShot PRIVATE core src swtd-remote)
    target_compile_definitions(CopycatShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Build_Standalone=0 JucePlugin_VersionString="${C0PYC4T_VERSION}" JucePlugin_Name="C0PYC4T"
        JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
    target_link_libraries(CopycatShot PRIVATE CopycatData juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
