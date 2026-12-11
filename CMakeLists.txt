cmake_minimum_required(VERSION 3.22)

project(GranularDiSynth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Core: onset detection / pitch tracking / grain engine. Header-only and
# pure DSP — no audio-processor or GUI dependencies — so it's unit-testable
# without building the plugin shell. Same split as MidiDestruct.
# ---------------------------------------------------------------------------
add_library(GranularDiSynthCore INTERFACE)

target_include_directories(GranularDiSynthCore INTERFACE Source)

target_link_libraries(GranularDiSynthCore INTERFACE
    juce::juce_core
    juce::juce_audio_basics
)

target_compile_definitions(GranularDiSynthCore INTERFACE
    JUCE_STRICT_REFCOUNTEDPOINTER=1
)

# ---------------------------------------------------------------------------
# Plugin: VST3 + AU + Standalone
# ---------------------------------------------------------------------------
juce_add_plugin(GranularDiSynthPlugin
    PRODUCT_NAME "Granular-DI-Synth"
    COMPANY_NAME "Gary A. Newsome"
    BUNDLE_ID "com.granulardisynth.plugin"
    PLUGIN_MANUFACTURER_CODE Gnws
    PLUGIN_CODE Grds
    FORMATS VST3 AU Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES "Fx"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
)

target_sources(GranularDiSynthPlugin PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(GranularDiSynthPlugin PRIVATE Source)

target_compile_definitions(GranularDiSynthPlugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(GranularDiSynthPlugin
    PRIVATE
        GranularDiSynthCore
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Tests: DSP unit tests, plus the processor compiled straight in so sample
# loading and saved state can be checked without a host.
# ---------------------------------------------------------------------------
enable_testing()

add_executable(GranularDiSynthTests
    Tests/TestRunner.cpp
    Tests/OnsetDetectorTests.cpp
    Tests/PitchTrackerTests.cpp
    Tests/GrainEngineTests.cpp
    Tests/CloudEngineTests.cpp
    Tests/SampleLoadingTests.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_link_libraries(GranularDiSynthTests
    PRIVATE
        GranularDiSynthCore
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
)

target_compile_definitions(GranularDiSynthTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

add_test(NAME GranularDiSynthTests COMMAND GranularDiSynthTests)
