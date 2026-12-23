cmake_minimum_required(VERSION 3.22)

project(SliceChaos VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optional local JUCE path: cmake -B build -DSliceChaos_LOCAL_JUCE_PATH=/path/to/JUCE
set(SliceChaos_LOCAL_JUCE_PATH "" CACHE PATH "Optional path to a local JUCE 8 checkout")

if(SliceChaos_LOCAL_JUCE_PATH AND EXISTS "${SliceChaos_LOCAL_JUCE_PATH}/CMakeLists.txt")
    message(STATUS "Using local JUCE from: ${SliceChaos_LOCAL_JUCE_PATH}")
    add_subdirectory("${SliceChaos_LOCAL_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SliceChaos
    COMPANY_NAME "M46Audio"
    PLUGIN_MANUFACTURER_CODE M46A
    PLUGIN_CODE SCh1
    FORMATS VST3 Standalone
    PRODUCT_NAME "SliceChaos"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx" "Distortion" "Modulation"
)

target_sources(SliceChaos
    PRIVATE
        Source/DSP/SliceChaosEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
)

target_include_directories(SliceChaos
    PRIVATE
        Source
        Source/DSP
)

target_compile_definitions(SliceChaos
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(SliceChaos
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_graphics
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Optional standalone C++17 DSP unit test target (no JUCE dependency)
option(SLICECHAOS_BUILD_TESTS "Build standalone DSP unit test" ON)
if(SLICECHAOS_BUILD_TESTS)
    add_executable(SliceChaosDSPTest
        Source/DSP/SliceChaosEngine.cpp
        Tests/dsp_unit_test.cpp
    )
    target_include_directories(SliceChaosDSPTest PRIVATE Source/DSP)
endif()
