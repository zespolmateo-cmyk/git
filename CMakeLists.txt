cmake_minimum_required(VERSION 3.22)

project(MateoChoir VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime: the plugin works without installing the VC++ redistributable
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(MATEO_BUILD_TESTS "Build the DSP tests and the UI snapshot tool" OFF)

# JUCE: local copy (-DJUCE_DIR=...) or downloaded automatically
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Embedded resources (faces downloaded by the build workflow land in Resources/faces)
file(GLOB MATEO_FACE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/faces/*.jpg"
    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/faces/*.png")

juce_add_binary_data(MateoChoirData
    HEADER_NAME MateoChoirData.h
    NAMESPACE MateoChoirData
    SOURCES Resources/about.txt ${MATEO_FACE_FILES})
set_target_properties(MateoChoirData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(MATEO_DSP_SOURCES
    Source/PitchDetector.cpp
    Source/ChoirEngine.cpp
    Source/Take.cpp
    Source/TakePlayer.cpp)

set(MATEO_SOURCES
    ${MATEO_DSP_SOURCES}
    Source/TakeManager.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/MateoLookAndFeel.cpp
    Source/FaceStore.cpp
    Source/Components.cpp
    Source/NoteEditor.cpp
    Source/Content.cpp)

set(MATEO_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# ---- The plugin
juce_add_plugin(MateoChoir
    COMPANY_NAME "Mateo"
    COMPANY_WEBSITE ""
    PLUGIN_MANUFACTURER_CODE Mteo
    PLUGIN_CODE MChr
    FORMATS VST3
    PRODUCT_NAME "Mateo Choir"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx "Pitch Shift")

target_sources(MateoChoir PRIVATE ${MATEO_SOURCES})
target_compile_definitions(MateoChoir PUBLIC ${MATEO_DEFS})
target_link_libraries(MateoChoir
    PRIVATE
        MateoChoirData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Tests (Linux/Windows console tools, not needed for the plugin)
if(MATEO_BUILD_TESTS)
    juce_add_console_app(MateoChoirTests PRODUCT_NAME "MateoChoirTests")
    target_sources(MateoChoirTests PRIVATE tests/EngineTests.cpp ${MATEO_DSP_SOURCES})
    target_compile_definitions(MateoChoirTests PRIVATE ${MATEO_DEFS})
    target_link_libraries(MateoChoirTests PRIVATE
        juce::juce_audio_basics juce::juce_dsp
        juce::juce_recommended_config_flags)

    juce_add_console_app(MateoChoirTakeTests PRODUCT_NAME "MateoChoirTakeTests")
    target_sources(MateoChoirTakeTests PRIVATE tests/TakeTests.cpp ${MATEO_SOURCES})
    target_compile_definitions(MateoChoirTakeTests PRIVATE ${MATEO_DEFS} MATEO_SNAPSHOT=1)
    target_link_libraries(MateoChoirTakeTests PRIVATE
        MateoChoirData
        juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)

    juce_add_console_app(MateoChoirSnapshot PRODUCT_NAME "MateoChoirSnapshot")
    target_sources(MateoChoirSnapshot PRIVATE tests/Snapshot.cpp ${MATEO_SOURCES})
    target_compile_definitions(MateoChoirSnapshot PRIVATE ${MATEO_DEFS} MATEO_SNAPSHOT=1)
    target_link_libraries(MateoChoirSnapshot PRIVATE
        MateoChoirData
        juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
