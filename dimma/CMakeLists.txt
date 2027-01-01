cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS to support")

project(Dimma VERSION 1.0.0 LANGUAGES C CXX)

# Windows: carry the C++ runtime inside the plug-in, so there is nothing else to install.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    add_compile_options(/utf-8)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DIMMA_TESTS "Build the offline tests" ON)
option(DIMMA_LTO "Link-time optimisation (slower to build)" ON)

# Point -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE at a local copy to skip the download.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

set(DIMMA_FORMATS VST3)
if(APPLE)
    list(APPEND DIMMA_FORMATS AU)
endif()

juce_add_plugin(Dimma
    PRODUCT_NAME "Dimma"
    COMPANY_NAME "Dimma"
    BUNDLE_ID "se.dimma.synth"
    PLUGIN_MANUFACTURER_CODE Dmma
    PLUGIN_CODE Dim1
    DESCRIPTION "Dub chord synth"
    FORMATS ${DIMMA_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(DimmaFonts
    HEADER_NAME DimmaFontsData.h
    NAMESPACE DimmaFonts
    SOURCES Resources/Barlow-Medium.ttf Resources/Barlow-SemiBold.ttf Resources/Jost-SemiBold.ttf)

target_sources(Dimma PRIVATE
    Source/Dice.cpp
    Source/Engine.cpp
    Source/Look.cpp
    Source/Params.cpp
    Source/PluginEditor.cpp
    Source/PluginProcessor.cpp
    Source/Values.cpp)

target_compile_definitions(Dimma PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Dimma
    PRIVATE
        DimmaFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        $<$<BOOL:${DIMMA_LTO}>:juce::juce_recommended_lto_flags>
        juce::juce_recommended_warning_flags)

# Dimma as a program of its own, played from a Launch Control XL 3. Not on
# Windows, where the controller's ports have other names.
if(NOT WIN32)
    juce_add_gui_app(DimmaApp
        PRODUCT_NAME "Dimma"
        COMPANY_NAME "Dimma"
        BUNDLE_ID "se.dimma.synth.app"
        ICON_BIG App/icon.png)
    target_sources(DimmaApp PRIVATE App/App.cpp App/Surface.cpp)
    target_include_directories(DimmaApp PRIVATE App Source $<TARGET_PROPERTY:Dimma,INCLUDE_DIRECTORIES>)
    target_compile_definitions(DimmaApp PRIVATE $<TARGET_PROPERTY:Dimma,COMPILE_DEFINITIONS>)
    target_link_libraries(DimmaApp PRIVATE Dimma)
    # The plug-in has its own idea of this one, and JUCE reads neither.
    get_target_property(defs DimmaApp COMPILE_DEFINITIONS)
    list(REMOVE_ITEM defs JUCE_STANDALONE_APPLICATION=1)
    set_target_properties(DimmaApp PROPERTIES COMPILE_DEFINITIONS "${defs}")
endif()

if(DIMMA_TESTS)
    add_executable(DimmaTests Tests/Tests.cpp App/Surface.cpp Mobile/Core.cpp)
    target_include_directories(DimmaTests PRIVATE App Source $<TARGET_PROPERTY:Dimma,INCLUDE_DIRECTORIES>)
    target_compile_definitions(DimmaTests PRIVATE DIMMA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" $<TARGET_PROPERTY:Dimma,COMPILE_DEFINITIONS>)
    target_link_libraries(DimmaTests PRIVATE Dimma)
    if(APPLE)
        set_target_properties(DimmaTests PROPERTIES LINKER_LANGUAGE CXX)
    endif()
endif()
