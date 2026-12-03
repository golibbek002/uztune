cmake_minimum_required(VERSION 3.22)
project(UzTune VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically the first time you configure.
# (To use a copy you already have: -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(UzTune
    COMPANY_NAME               "UzTune"
    PRODUCT_NAME               "UzTune"
    PLUGIN_MANUFACTURER_CODE   Uztn
    PLUGIN_CODE                Uzt1
    FORMATS                    VST3 Standalone
    VST3_CATEGORIES            Fx
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    COPY_PLUGIN_AFTER_BUILD    FALSE)

target_sources(UzTune PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/dsp/AutoTuneEngine.h
    Source/dsp/PitchShifter.h
    Source/dsp/Scale.h
    Source/dsp/Yin.h)

target_compile_definitions(UzTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(UzTune
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
