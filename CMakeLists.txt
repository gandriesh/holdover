cmake_minimum_required(VERSION 3.22)

# Universal binary: Intel + Apple Silicon Macs
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(Holdover VERSION 0.6.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    add_subdirectory(../JUCE JUCE)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(HOLDOVER_FORMATS AU VST3)
else()
    set(HOLDOVER_FORMATS VST3)
endif()

juce_add_plugin(Holdover
    COMPANY_NAME "Andriesh Gandrabur"
    BUNDLE_ID "com.andriesh.holdover"
    PLUGIN_MANUFACTURER_CODE Andr
    PLUGIN_CODE Hldv
    FORMATS ${HOLDOVER_FORMATS}
    PRODUCT_NAME "Holdover"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Delay
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(HoldoverData SOURCES Resources/HoldoverSerif.ttf Resources/ShareTechMono-Regular.ttf)
set_target_properties(HoldoverData PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Holdover PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(Holdover PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Holdover
    PRIVATE HoldoverData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(HOLDOVER_TESTS)
    juce_add_console_app(HoldoverTests PRODUCT_NAME "HoldoverTests")
    target_sources(HoldoverTests PRIVATE Tests/ProcessorTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(HoldoverTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(HoldoverTests PRIVATE HoldoverData juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()

if(HOLDOVER_TESTS)
    juce_add_console_app(HoldoverBench PRODUCT_NAME "HoldoverBench")
    target_sources(HoldoverBench PRIVATE Tests/Bench.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(HoldoverBench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(HoldoverBench PRIVATE HoldoverData juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
