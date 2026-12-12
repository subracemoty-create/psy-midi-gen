cmake_minimum_required(VERSION 3.22)
project(GoaCallResponse VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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

# Wrap the web app (../app.html) into the plugin UI at configure time
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(GOA_UI ${CMAKE_CURRENT_BINARY_DIR}/plugin_ui.html)
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../wrap.py ${CMAKE_CURRENT_SOURCE_DIR}/../app.html ${GOA_UI}
    RESULT_VARIABLE GOA_WRAP_RESULT)
if(NOT GOA_WRAP_RESULT EQUAL 0)
    message(FATAL_ERROR "wrap.py failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../app.html ${CMAKE_CURRENT_SOURCE_DIR}/../wrap.py)

if(APPLE)
    set(GOA_FORMATS AU VST3 Standalone)
else()
    set(GOA_FORMATS VST3 Standalone)
endif()

juce_add_plugin(GoaCallResponse
    COMPANY_NAME "Moty"
    BUNDLE_ID com.moty.goacallresponse
    PLUGIN_MANUFACTURER_CODE Moty
    PLUGIN_CODE GoaC
    PRODUCT_NAME "Goa Call and Response"
    PLUGIN_NAME "Goa Call & Response"
    FORMATS ${GOA_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    NEEDS_WEB_BROWSER TRUE
    VST3_CATEGORIES Instrument Synth Generator
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(GoaAssets SOURCES ${GOA_UI})

target_sources(GoaCallResponse PRIVATE
    Source/GoaProcessor.cpp
    Source/GoaEditor.cpp)

target_compile_definitions(GoaCallResponse PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(GoaCallResponse
    PRIVATE
        GoaAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional headless test harness
if(GOA_BUILD_TESTS)
    juce_add_console_app(GoaTest PRODUCT_NAME "GoaTest" NEEDS_WEB_BROWSER TRUE)
    target_sources(GoaTest PRIVATE ${GOA_TEST_SOURCE} Source/GoaProcessor.cpp Source/GoaEditor.cpp)
    target_compile_definitions(GoaTest PRIVATE JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JucePlugin_Name="Goa Call & Response")
    target_link_libraries(GoaTest PRIVATE GoaAssets juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
