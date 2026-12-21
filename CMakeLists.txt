cmake_minimum_required(VERSION 3.22)

# macOS: build a universal (Apple Silicon + Intel) binary by default.
# These must be set before project() to take effect; CI also passes
# -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" explicitly.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
    endif()
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    endif()
endif()

project(DJDD_VSTs VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

#==============================================================================
# JUCE 8.0.4, pinned.
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

#==============================================================================
# djdd_add_plugin(<slug> <TargetName> "<Product Name>" <PLUGIN_CODE> [options])
#
# Creates a VST3 + AU plugin from plugins/<slug>/*.cpp plus
# the shared framework in shared/. The plugin directory must provide
# createPluginFilter() in one of its .cpp files.
#
# Options:
#   STANDALONE             also build the Standalone app, with the icon at
#                          assets/icons/<slug>-{1024,256}.png (ICON_BIG /
#                          ICON_SMALL; JUCE generates .icns / .ico). Only
#                          DJDD-303/808/909/SEQ get this (Bobby, 21 Dec
#                          2026) — every other plugin, noise included, is
#                          VST3 + AU only.
#   SYNTH                  instrument: IS_SYNTH + NEEDS_MIDI_INPUT TRUE
#   VERSION <x.y.z>        plugin version (default 1.0.0)
#   BUNDLE_ID <id>         bundle identifier (default online.djdd.<slug>)
#   KEYBOARD_FOCUS         EDITOR_WANTS_KEYBOARD_FOCUS TRUE (search field)
#   NO_SHARED              do not compile shared/ into this plugin
#   DEFS <def>...          extra compile definitions
function(djdd_add_plugin slug target_name product_name plugin_code)
    cmake_parse_arguments(PARSE_ARGV 4 ARG
        "KEYBOARD_FOCUS;NO_SHARED;SYNTH;STANDALONE" "VERSION;BUNDLE_ID" "DEFS")
    if(NOT ARG_VERSION)
        set(ARG_VERSION 1.0.0)
    endif()
    if(NOT ARG_BUNDLE_ID)
        set(ARG_BUNDLE_ID "online.djdd.${slug}")
    endif()
    if(ARG_KEYBOARD_FOCUS)
        set(keyboard_focus TRUE)
    else()
        set(keyboard_focus FALSE)
    endif()
    if(ARG_SYNTH)
        set(is_synth TRUE)
        set(needs_midi_input TRUE)
    else()
        set(is_synth FALSE)
        set(needs_midi_input FALSE)
    endif()

    if(ARG_STANDALONE)
        set(plugin_formats VST3 AU Standalone)
        set(plugin_icons
            ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/${slug}-1024.png"
            ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/${slug}-256.png")
    else()
        set(plugin_formats VST3 AU)
        set(plugin_icons)
    endif()

    juce_add_plugin(${target_name}
        VERSION ${ARG_VERSION}
        COMPANY_NAME "DJDD"
        BUNDLE_ID "${ARG_BUNDLE_ID}"
        PLUGIN_MANUFACTURER_CODE Djdd
        PLUGIN_CODE ${plugin_code}
        FORMATS ${plugin_formats}
        ${plugin_icons}
        PRODUCT_NAME "${product_name}"
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT ${needs_midi_input}
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS ${keyboard_focus}
        COPY_PLUGIN_AFTER_BUILD FALSE
    )

    # Generates JuceHeader.h for plugin code that wants it; the shared
    # framework includes JUCE modules directly.
    juce_generate_juce_header(${target_name})

    file(GLOB plugin_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/${slug}/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/${slug}/*.h"
    )
    file(GLOB shared_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/shared/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/shared/*.h"
    )

    if(ARG_NO_SHARED)
        target_sources(${target_name} PRIVATE ${plugin_sources})
    else()
        target_sources(${target_name} PRIVATE ${plugin_sources} ${shared_sources})
    endif()

    target_include_directories(${target_name} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/shared"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/${slug}"
    )

    target_compile_features(${target_name} PRIVATE cxx_std_17)

    target_compile_definitions(${target_name} PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        ${ARG_DEFS}
    )

    if(MSVC)
        target_compile_options(${target_name} PRIVATE /MP /utf-8)
    endif()

    target_link_libraries(${target_name}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_cryptography # SHA256 for the licence cache (License.cpp)
        PUBLIC
            juce::juce_recommended_config_flags
    )
endfunction()

#==============================================================================
# The DJDD suite.
djdd_add_plugin(beat-fx        DjddBeatFx        "DJM Beat FX"        DjBF)
djdd_add_plugin(sound-color-fx DjddSoundColorFx  "DJM Sound Color FX" DjSC)
djdd_add_plugin(rmx-fx         DjddRmxFx         "RMX FX"             DjRM)
djdd_add_plugin(xone-eq        DjddXoneEq        "Xone EQ"            DjXE)
djdd_add_plugin(djm-eq         DjddDjmEq         "DJM EQ"             DjDE)
djdd_add_plugin(xone-fx        DjddXoneFx        "XONE FX"            DjXF)
djdd_add_plugin(model-1        DjddModel1        "MODEL 1"            DjM1)
djdd_add_plugin(urei-1620      DjddUrei1620      "UREI 1620"          DjU1)
djdd_add_plugin(dd-8           DjddDd8           "DD-8"               DjD8)
djdd_add_plugin(rv-6           DjddRv6           "RV-6"               DjR6)
djdd_add_plugin(re-2           DjddRe2           "RE-2"               DjR2)
djdd_add_plugin(djdd-303       Djdd303           "DJDD-303"           Dj33 SYNTH STANDALONE KEYBOARD_FOCUS)
djdd_add_plugin(djdd-808       Djdd808           "DJDD-808"           Dj88 SYNTH STANDALONE KEYBOARD_FOCUS)
djdd_add_plugin(djdd-909       Djdd909           "DJDD-909"           Dj99 SYNTH STANDALONE KEYBOARD_FOCUS)
djdd_add_plugin(djdd-seq       DjddSeq           "DJDD-SEQ"           DjSQ SYNTH STANDALONE KEYBOARD_FOCUS DEFS JUCE_USE_MP3AUDIOFORMAT=1)

#==============================================================================
# noise — sample-browser plugin for the noise desktop app. NOT part of the
# US$20 FX suite and NOT built by CI (Bobby, 21 Dec 2026): opt in locally
# with -DDJDD_BUILD_NOISE=ON. Versioned with the noise desktop app
# (pubspec 1.0.0), not the suite 1.0.<run> number. Own licence module
# against the noise licence worker — shared/License.cpp (direct Gumroad)
# must not be used here.
option(DJDD_BUILD_NOISE "Build the noise plugin (not part of the DJDD suite / CI)" OFF)
if(DJDD_BUILD_NOISE)
    djdd_add_plugin(noise DjddNoise "noise" Nois
        VERSION 1.0.0
        BUNDLE_ID "com.nails808.noise.plugin"
        KEYBOARD_FOCUS
        NO_SHARED
        DEFS JUCE_USE_MP3AUDIOFORMAT=1)
endif()

#==============================================================================
# Optional headless editor snapshot tools (GUI mockups):
#   cmake -DDJDD_SNAPSHOT_TOOLS=ON ... && cmake --build . --target DjddSnapshotBeatFx
#   ./DjddSnapshotBeatFx_artefacts/Release/DjddSnapshotBeatFx out.png 2
option(DJDD_SNAPSHOT_TOOLS "Build editor snapshot tools" OFF)
if(DJDD_SNAPSHOT_TOOLS)
    function(djdd_add_snapshot plugin_target)
        string(SUBSTRING ${plugin_target} 4 -1 short)
        juce_add_console_app(DjddSnapshot${short}
            PRODUCT_NAME "DjddSnapshot${short}")
        target_sources(DjddSnapshot${short} PRIVATE tools/snapshot.cpp)
        target_compile_definitions(DjddSnapshot${short} PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(DjddSnapshot${short} PRIVATE
            ${plugin_target}
            juce::juce_audio_utils
            juce::juce_gui_basics
            juce::juce_recommended_config_flags)
    endfunction()
    set(snapshot_targets DjddBeatFx DjddSoundColorFx DjddRmxFx DjddXoneEq
        DjddDjmEq DjddXoneFx DjddModel1 DjddUrei1620 DjddDd8 DjddRv6 DjddRe2
        Djdd303 Djdd808 Djdd909 DjddSeq)
    if(DJDD_BUILD_NOISE)
        list(APPEND snapshot_targets DjddNoise)
    endif()
    foreach(t IN LISTS snapshot_targets)
        djdd_add_snapshot(${t})
    endforeach()
endif()

# Optional headless regression tests (tempo sync / wet-dry):
#   cmake -DDJDD_TEST_TOOLS=ON ... && cmake --build . --target DjddTestBeatFx
#   DJDD_LICENSE_BYPASS=1 ./DjddTestBeatFx_artefacts/Release/DjddTestBeatFx
option(DJDD_TEST_TOOLS "Build headless regression tests" OFF)
if(DJDD_TEST_TOOLS)
    juce_add_console_app(DjddTestBeatFx PRODUCT_NAME "DjddTestBeatFx")
    target_sources(DjddTestBeatFx PRIVATE tools/test_beatfx.cpp)
    target_compile_definitions(DjddTestBeatFx PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(DjddTestBeatFx PRIVATE
        DjddBeatFx juce::juce_audio_utils juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
