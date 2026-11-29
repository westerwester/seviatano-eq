# ==============================================================================
#  SEVIATANO EQ - parametric equaliser 10 Hz - 30 kHz (VST3)
#  C++17 + JUCE 8 + CMake
#
#  Windows (Visual Studio 2022):
#     cmake -B build -G "Visual Studio 17 2022" -A x64
#     cmake --build build --config Release --target SeviatanoEQ_VST3
#  macOS:
#     cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
#     cmake --build build --config Release --target SeviatanoEQ_VST3
#  Linux:
#     cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
#
#  JUCE is downloaded automatically (FetchContent). To use a local checkout:
#     -DSEVIATANO_JUCE_DIR=/path/to/JUCE
# ==============================================================================
cmake_minimum_required (VERSION 3.22)

set (CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # no VC++ redist needed

project (SEVIATANO_EQ VERSION 1.0.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

option (SEVIATANO_BUILD_TESTS "Build the DSP and plugin test executables" ON)
set (SEVIATANO_JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")

if (SEVIATANO_JUCE_DIR)
    add_subdirectory ("${SEVIATANO_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable (JUCE)
endif()

# ------------------------------------------------------------------------------
set (SEVIATANO_DSP_SOURCES
    Source/dsp/FilterDesign.cpp
    Source/dsp/BandProcessor.cpp
    Source/dsp/EQEngine.cpp
    Source/dsp/Analysis.cpp)

set (SEVIATANO_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/core/ParameterManager.cpp
    Source/core/StateManager.cpp
    Source/core/PresetManager.cpp
    Source/gui/Theme.cpp
    Source/gui/Widgets.cpp
    Source/gui/EditorContext.cpp
    Source/gui/AnalyzerModel.cpp
    Source/gui/EQGraph.cpp
    Source/gui/Panels.cpp
    Source/gui/Bars.cpp)

juce_add_binary_data (SeviatanoAssets
    SOURCES
        Assets/fonts/PoppinsRegular.ttf
        Assets/fonts/PoppinsMedium.ttf
        Assets/fonts/PoppinsBold.ttf
        Assets/images/mascot.png
        Assets/images/fish_logo.png)
set_target_properties (SeviatanoAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

set (SEVIATANO_FORMATS VST3)
if (APPLE)
    list (APPEND SEVIATANO_FORMATS AU)
endif()

juce_add_plugin (SeviatanoEQ
    COMPANY_NAME                "Seviatano"
    PLUGIN_MANUFACTURER_CODE    Svtn
    PLUGIN_CODE                 Sveq
    FORMATS                     ${SEVIATANO_FORMATS}
    PRODUCT_NAME                "Seviatano EQ"
    VERSION                     1.0.0
    DESCRIPTION                 "Parametric EQ 10 Hz - 30 kHz"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx EQ
    AU_MAIN_TYPE                kAudioUnitType_Effect
    BUNDLE_ID                   com.seviatano.eq)

target_sources (SeviatanoEQ PRIVATE ${SEVIATANO_DSP_SOURCES} ${SEVIATANO_PLUGIN_SOURCES})
target_include_directories (SeviatanoEQ PRIVATE Source)

target_compile_definitions (SeviatanoEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries (SeviatanoEQ
    PRIVATE
        SeviatanoAssets
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------------------
if (SEVIATANO_BUILD_TESTS)
    enable_testing()

    # 1) DSP core tests (no JUCE)
    add_executable (SeviatanoDspTests tests/DspTests.cpp ${SEVIATANO_DSP_SOURCES})
    target_include_directories (SeviatanoDspTests PRIVATE Source)
    add_test (NAME dsp_tests COMMAND SeviatanoDspTests)

    # 2) Whole-plugin tests: real AudioProcessor + editor screenshots
    juce_add_console_app (SeviatanoPluginTests PRODUCT_NAME "SeviatanoPluginTests")
    target_sources (SeviatanoPluginTests PRIVATE tests/PluginTests.cpp ${SEVIATANO_DSP_SOURCES} ${SEVIATANO_PLUGIN_SOURCES})
    target_include_directories (SeviatanoPluginTests PRIVATE Source)
    target_compile_definitions (SeviatanoPluginTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_PLUGINHOST_VST3=1)
    target_link_libraries (SeviatanoPluginTests
        PRIVATE
            SeviatanoAssets
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test (NAME plugin_tests COMMAND SeviatanoPluginTests)
endif()
