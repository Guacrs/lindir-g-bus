cmake_minimum_required(VERSION 3.22)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

project(LindirGBus
    VERSION 0.3.5
    DESCRIPTION "Lindir G Bus"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# JUCE 7 is dual-licensed GPL-3.0 / commercial. JUCE 8 and later are AGPL-3.0.
# This personal-use project stays on the GPL line, the same as Lindir EQ.
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 7.0.14-security
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.9.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

add_library(LindirGBusCore STATIC
    Source/DSP/BusCompressor.cpp
    Source/DSP/ConsoleDetector.cpp
    Source/State/PluginState.cpp
    Source/State/StateSnapshot.cpp
    Source/State/CompareSlots.cpp
    Source/State/ParameterHistory.cpp
    Source/State/PresetLibrary.cpp
    Source/PluginProcessor.cpp
    Source/UI/PluginEditor.cpp
    Source/UI/NeedleMeter.cpp
    Source/UI/KnobLook.cpp)

target_include_directories(LindirGBusCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Source")

# The version the Audio Unit reports to the host comes from project() above.
# The tests check it against the newest shipped stage in ROADMAP.md, so a
# release cannot go out with an old number again.
target_compile_definitions(LindirGBusCore PUBLIC LINDIRG_VERSION_STRING="${PROJECT_VERSION}")

target_compile_definitions(LindirGBusCore
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LindirGBusCore
    PUBLIC
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    PRIVATE
        juce::juce_recommended_warning_flags)

set_target_properties(LindirGBusCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Audio Unit only. VST3, AAX, and standalone are intentionally not built.
if(APPLE)
    juce_add_plugin(LindirGBus
        COMPANY_NAME "Guacrs"
        COMPANY_COPYRIGHT "Copyright (c) 2026 Guacrs"
        BUNDLE_ID com.guacrs.lindirgbus
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Guac
        PLUGIN_CODE Lngb
        FORMATS AU
        PRODUCT_NAME "Lindir G Bus"
        PLUGIN_NAME "Lindir G Bus"
        AU_MAIN_TYPE kAudioUnitType_Effect
        AU_EXPORT_PREFIX LindirGBus
        DESCRIPTION "Lindir G Bus")

    target_sources(LindirGBus PRIVATE Source/PluginEntry.cpp)

    target_compile_definitions(LindirGBus
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(LindirGBus
        PUBLIC
            LindirGBusCore
            juce::juce_recommended_config_flags
        PRIVATE
            juce::juce_recommended_warning_flags)
else()
    message(STATUS "Lindir G Bus Audio Unit is built on macOS only. Configuring the unit tests.")
endif()

juce_add_console_app(LindirGBusScreenshot
    PRODUCT_NAME "LindirGBusScreenshot"
    COMPANY_NAME "Guacrs"
    BUNDLE_ID com.guacrs.lindirgbus.screenshot
    PLUGIN_MANUFACTURER_CODE Guac
    PLUGIN_CODE Gsht
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(LindirGBusScreenshot PRIVATE tools/RenderEditor.cpp)

target_compile_definitions(LindirGBusScreenshot
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LindirGBusScreenshot
    PRIVATE
        LindirGBusCore
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

juce_add_console_app(LindirGBusMeasure
    PRODUCT_NAME "LindirGBusMeasure"
    COMPANY_NAME "Guacrs"
    BUNDLE_ID com.guacrs.lindirgbus.measure
    PLUGIN_MANUFACTURER_CODE Guac
    PLUGIN_CODE Gmes
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(LindirGBusMeasure PRIVATE tools/Measure.cpp)
target_compile_definitions(LindirGBusMeasure PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(LindirGBusMeasure
    PRIVATE
        LindirGBusCore
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

add_executable(LindirGBusTests
    tests/Main.cpp
    tests/CurveTests.cpp
    tests/BallisticsTests.cpp
    tests/SidechainTests.cpp
    tests/ConsoleTests.cpp
    tests/ReviewFixTests.cpp
    tests/PluginTests.cpp
    tests/UiTests.cpp
    tests/BugFixTests.cpp
    tests/OversamplingTests.cpp
    tests/ColourTests.cpp
    tests/SidechainHighPassTests.cpp
    tests/HistoryCompareTests.cpp
    tests/OutputTests.cpp
    tests/ExtendedTests.cpp
    tests/StereoTests.cpp
    tests/NoiseTests.cpp
    tests/TimeTests.cpp)

target_link_libraries(LindirGBusTests
    PRIVATE
        LindirGBusCore
        Catch2::Catch2)

target_compile_definitions(LindirGBusTests PRIVATE LINDIRG_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

include(CTest)
include(Catch)
catch_discover_tests(LindirGBusTests)
