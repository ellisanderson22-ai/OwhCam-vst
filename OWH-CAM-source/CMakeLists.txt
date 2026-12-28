cmake_minimum_required(VERSION 3.22)
project(OWHCAM VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(OWHCAM
    COMPANY_NAME "Rowh Audio"
    BUNDLE_ID com.rowhaudio.owhcam
    PLUGIN_MANUFACTURER_CODE Rowh
    PLUGIN_CODE OwhC
    FORMATS VST3 Standalone
    PRODUCT_NAME "OWH CAM"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Mastering)

target_sources(OWHCAM PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(OWHCAM PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_CAMERA=1)

target_link_libraries(OWHCAM PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_osc
    juce::juce_video
    juce::juce_recommended_config_flags
    # no LTO: negligible audio benefit here, much slower links
    juce::juce_recommended_warning_flags)
