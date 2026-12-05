cmake_minimum_required(VERSION 3.22)
project(PsyMidiGen VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if given (-DJUCE_DIR=...), otherwise download JUCE 8.0.4
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(PSY_FORMATS AU VST3 Standalone)
else()
    set(PSY_FORMATS VST3 Standalone)
endif()

juce_add_plugin(PsyMidiGen
    COMPANY_NAME "Moty"
    BUNDLE_ID com.moty.psymidigen
    PLUGIN_MANUFACTURER_CODE Moty
    PLUGIN_CODE PsyG
    PRODUCT_NAME "Psy MIDI Gen"
    FORMATS ${PSY_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    NEEDS_WEB_BROWSER TRUE
    VST3_CATEGORIES Instrument Synth Generator
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(PsyAssets SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../index.html)

target_sources(PsyMidiGen PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(PsyMidiGen PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0)

target_link_libraries(PsyMidiGen
    PRIVATE
        PsyAssets
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional headless test harness (not built by default)
if(PSY_BUILD_TESTS)
    juce_add_console_app(PsyTest PRODUCT_NAME "PsyTest" NEEDS_WEB_BROWSER TRUE)
    target_sources(PsyTest PRIVATE ${PSY_TEST_SOURCE} Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(PsyTest PRIVATE JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JucePlugin_Name="Psy MIDI Gen")
    target_link_libraries(PsyTest PRIVATE PsyAssets juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
