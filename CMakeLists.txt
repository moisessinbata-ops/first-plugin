cmake_minimum_required(VERSION 3.22)
project(NamRack VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 7.0.12
    GIT_SHALLOW TRUE)

# NeuralAmpModelerCore (usa Eigen como submodulo). Se usa "main" para tener
# las arquitecturas más recientes (A2). SOURCE_SUBDIR falso => solo descarga.
FetchContent_Declare(namcore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG main
    GIT_SUBMODULES_RECURSE TRUE
    SOURCE_SUBDIR _no_cmake_)

FetchContent_MakeAvailable(JUCE namcore)

file(GLOB_RECURSE NAM_SOURCES CONFIGURE_DEPENDS ${namcore_SOURCE_DIR}/NAM/*.cpp)

juce_add_plugin(NamRack
    COMPANY_NAME "NamRack"
    PRODUCT_NAME "NAM Rack"
    PLUGIN_MANUFACTURER_CODE Nmrk
    PLUGIN_CODE Nrck
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(NamRack PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${NAM_SOURCES})

target_include_directories(NamRack PRIVATE
    ${namcore_SOURCE_DIR}
    ${namcore_SOURCE_DIR}/Dependencies/eigen
    ${namcore_SOURCE_DIR}/Dependencies/nlohmann)

target_compile_definitions(NamRack PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if (MSVC)
    target_compile_options(NamRack PRIVATE /bigobj)
endif()

target_link_libraries(NamRack PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)
