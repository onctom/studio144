cmake_minimum_required(VERSION 3.22)

project(Studio144
    VERSION 1.0.0
    DESCRIPTION "Vintage four-track cassette workstation and plug-in host"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()

option(STUDIO144_BUILD_TESTS "Build the Studio144 engine tests" ON)
option(STUDIO144_BUILD_PREVIEW "Build the off-screen interface preview renderer" OFF)
#===============================================================================
# JUCE (local checkout if available, otherwise fetched from GitHub)
#===============================================================================
set(JUCE_DIR "$ENV{JUCE_DIR}" CACHE PATH
    "Path to a JUCE source tree. If empty, local ~/JUCE or FetchContent is used.")

if(NOT JUCE_DIR)
    if(EXISTS "$ENV{HOME}/JUCE/CMakeLists.txt")
        set(JUCE_DIR "$ENV{HOME}/JUCE" CACHE PATH
            "Path to a JUCE source tree. If empty, local ~/JUCE or FetchContent is used." FORCE)
    elseif(EXISTS "$ENV{USERPROFILE}/JUCE/CMakeLists.txt")
        set(JUCE_DIR "$ENV{USERPROFILE}/JUCE" CACHE PATH
            "Path to a JUCE source tree. If empty, local ~/JUCE or FetchContent is used." FORCE)
    endif()
endif()

# JUCE 9.0.7 rejects incoming Linux XDND drags whose protocol version is
# greater than 3. Modern GNOME/GTK file managers announce version 5, which
# makes the desktop show the "forbidden" cursor. The protocol is
# forward-compatible, so accept any source version >= 3. Also fill in the
# XdndFinished accepted flag and performed action expected by XDND 5 sources.
function(studio144_patch_juce_drag_and_drop juce_root)
    if(NOT UNIX OR APPLE)
        return()
    endif()

    set(dnd_file "${juce_root}/modules/juce_gui_basics/native/juce_DragAndDrop_linux.cpp")
    if(NOT EXISTS "${dnd_file}")
        return()
    endif()

    file(READ "${dnd_file}" dnd_source)
    set(dnd_changed FALSE)

    set(old_guard "if (dndCurrentVersion < 3 || dndCurrentVersion > XWindowSystemUtilities::Atoms::DndVersion)")
    string(FIND "${dnd_source}" "${old_guard}" guard_pos)
    if(NOT guard_pos EQUAL -1)
        string(REPLACE "${old_guard}" "if (dndCurrentVersion < 3)" dnd_source "${dnd_source}")
        set(dnd_changed TRUE)
    endif()

    set(old_finish "msg.message_type = getAtoms().XdndFinished;")
    string(FIND "${dnd_source}" "${old_finish}" finish_pos)
    string(FIND "${dnd_source}" "msg.data.l[1] = 1;" finish_patch_pos)
    if(NOT finish_pos EQUAL -1 AND finish_patch_pos EQUAL -1)
        string(REPLACE "${old_finish}"
            "${old_finish}\n        msg.data.l[1] = 1; // accepted\n        msg.data.l[2] = (long) getAtoms().XdndActionCopy;"
            dnd_source "${dnd_source}")
        set(dnd_changed TRUE)
    endif()

    if(dnd_changed)
        file(WRITE "${dnd_file}" "${dnd_source}")
        message(STATUS "Studio144: patched JUCE Linux XDND handler for protocol versions > 3")
    endif()
endfunction()

if(JUCE_DIR)
    message(STATUS "Studio144: using local JUCE from ${JUCE_DIR}")
    studio144_patch_juce_drag_and_drop("${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    message(STATUS "Studio144: fetching JUCE 9.0.7 from GitHub")
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
    studio144_patch_juce_drag_and_drop("${juce_SOURCE_DIR}")
endif()

juce_add_binary_data(Studio144Assets
    HEADER_NAME Studio144Assets.h
    NAMESPACE Studio144Assets
    SOURCES
        Assets/onctom_logo.png
        Assets/fonts/BarlowCondensed-Regular.ttf
        Assets/fonts/BarlowCondensed-Medium.ttf
        Assets/fonts/BarlowCondensed-SemiBold.ttf)

set(STUDIO144_ENGINE_SOURCES
    Source/Engine/StudioTypes.h
    Source/Engine/ShelvingEq.h
    Source/Engine/AudioEngine.h
    Source/Engine/AudioEngine.cpp
    Source/Engine/PluginHost.cpp
    Source/Engine/Import.cpp
    Source/Engine/ProjectIO.cpp)

set(STUDIO144_UI_SOURCES
    Source/UI/Theme.h
    Source/UI/StudioLookAndFeel.h
    Source/UI/StudioLookAndFeel.cpp
    Source/UI/Widgets.h
    Source/UI/Widgets.cpp
    Source/UI/TapeTimeline.h
    Source/UI/TapeTimeline.cpp
    Source/UI/PluginBrowserPanel.h
    Source/UI/PluginBrowserPanel.cpp
    Source/UI/Dialogs.h
    Source/UI/Dialogs.cpp
    Source/UI/MainPanel.h
    Source/UI/MainPanel.cpp)

set(STUDIO144_APP_SOURCES
    Source/MainComponent.h
    Source/MainComponent.cpp
    Source/Main.cpp)

set(STUDIO144_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LV2=0)

if(APPLE)
    list(APPEND STUDIO144_COMMON_DEFINITIONS JUCE_PLUGINHOST_AU=1)
endif()

#===============================================================================
# Main application
#===============================================================================
juce_add_gui_app(Studio144
    PRODUCT_NAME "Studio144"
    COMPANY_NAME "oncTom"
    BUNDLE_ID "com.onctom.studio144"
    DESCRIPTION "Vintage four-track cassette workstation and plug-in host"
    VERSION ${PROJECT_VERSION}
    BUILD_VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Studio144 records audio from your audio interface inputs."
    BLUETOOTH_PERMISSION_ENABLED FALSE
    HARDENED_RUNTIME_ENABLED FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE)

target_sources(Studio144 PRIVATE
    ${STUDIO144_ENGINE_SOURCES}
    ${STUDIO144_UI_SOURCES}
    ${STUDIO144_APP_SOURCES})

target_include_directories(Studio144 PRIVATE Source)
target_compile_definitions(Studio144 PRIVATE
    ${STUDIO144_COMMON_DEFINITIONS}
    JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(Studio144
    PRIVATE
        Studio144Assets
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(APPLE)
    target_link_libraries(Studio144 PRIVATE
        "-framework AudioToolbox"
        "-framework CoreAudio"
        "-framework CoreMIDI"
        "-framework AVFoundation"
        "-framework Accelerate")
endif()

#===============================================================================
# Test console app
#===============================================================================
if(STUDIO144_BUILD_TESTS)
    juce_add_console_app(Studio144Tests PRODUCT_NAME "Studio144Tests")
    target_sources(Studio144Tests PRIVATE
        Source/Tests/Studio144Tests.cpp
        ${STUDIO144_ENGINE_SOURCES})
    target_include_directories(Studio144Tests PRIVATE Source)
    target_compile_definitions(Studio144Tests PRIVATE
        ${STUDIO144_COMMON_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(Studio144Tests
        PRIVATE
            juce::juce_audio_devices
            juce::juce_audio_formats
            juce::juce_audio_processors
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    enable_testing()
    add_test(NAME Studio144EngineTests COMMAND Studio144Tests)
endif()

#===============================================================================
# Off-screen preview renderer (UI development / documentation screenshots)
#===============================================================================
if(STUDIO144_BUILD_PREVIEW)
    juce_add_console_app(Studio144Preview PRODUCT_NAME "Studio144Preview")
    target_sources(Studio144Preview PRIVATE
        Source/Tools/PreviewRender.cpp
        ${STUDIO144_ENGINE_SOURCES}
        ${STUDIO144_UI_SOURCES})
    target_include_directories(Studio144Preview PRIVATE Source)
    target_compile_definitions(Studio144Preview PRIVATE
        ${STUDIO144_COMMON_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(Studio144Preview
        PRIVATE
            Studio144Assets
            juce::juce_audio_devices
            juce::juce_audio_formats
            juce::juce_audio_processors
            juce::juce_audio_utils
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
