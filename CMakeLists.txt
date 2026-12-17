cmake_minimum_required(VERSION 3.22)

# macOS: Apple Silicon + Intel in einer Datei, ab macOS 11
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures" FORCE)
endif()

project(AbbassyAssistant VERSION 1.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Analyse-Kern (ohne JUCE) + Tests -------------------------------------------------------
add_library(afg_core STATIC
    Source/Core/Analyzer.cpp
    Source/Core/Hub.cpp
    Source/Core/Profile.cpp
    Source/Core/Advisor.cpp
    Source/Core/PluginCatalog.cpp
    Source/Core/ExtraAdvisor.cpp
    Source/Core/RoleAdvisor.cpp
    Source/Core/Dsp.cpp
    Source/Core/Simulation.cpp
    Source/Core/Learn.cpp)
target_include_directories(afg_core PUBLIC Source/Core)
set_target_properties(afg_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
add_executable(afg_core_tests Tests/core_tests.cpp)
target_link_libraries(afg_core_tests PRIVATE afg_core)
add_test(NAME core COMMAND afg_core_tests)

# --- JUCE -------------------------------------------------------------------------------------
# Lokal: -DJUCE_PATH=/pfad/zu/JUCE, sonst wird JUCE automatisch geladen.
if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.18-security
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(AFG_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND AFG_FORMATS AU)
endif()

juce_add_plugin(AbbassyAssistant
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Abbassy"
    PRODUCT_NAME "Abbassy Assistant"
    PLUGIN_MANUFACTURER_CODE Abbs
    PLUGIN_CODE Asst
    FORMATS ${AFG_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_plugin(AbbassyConnector
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Abbassy"
    PRODUCT_NAME "Abbassy Connector"
    PLUGIN_MANUFACTURER_CODE Abbs
    PLUGIN_CODE Conn
    FORMATS ${AFG_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(AbbassyAssets SOURCES Assets/ma_logo.png)
set_target_properties(AbbassyAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(AbbassyAssistant PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ProfileStore.cpp
    Source/Panels.cpp
    Source/ReferenceLoader.cpp)

target_compile_definitions(AbbassyAssistant PUBLIC
    ABBASSY_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(AbbassyAssistant
    PRIVATE
        afg_core
        AbbassyAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

target_sources(AbbassyConnector PRIVATE
    Source/Connector/ConnectorProcessor.cpp
    Source/Connector/ConnectorEditor.cpp)

target_compile_definitions(AbbassyConnector PUBLIC
    ABBASSY_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_include_directories(AbbassyConnector PRIVATE Source)

target_link_libraries(AbbassyConnector
    PRIVATE
        afg_core
        AbbassyAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# --- Funktionstest des Plugins ohne DAW (optional): -DAFG_BUILD_HOST_TEST=ON ----------------------
option(AFG_BUILD_HOST_TEST "Build headless plugin test" OFF)
if(AFG_BUILD_HOST_TEST)
    juce_add_console_app(AbbassyHostTest PRODUCT_NAME "AbbassyHostTest")
    target_sources(AbbassyHostTest PRIVATE Tests/host_test.cpp)
    target_include_directories(AbbassyHostTest PRIVATE Source)
    target_compile_definitions(AbbassyHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(AbbassyHostTest PRIVATE AbbassyAssistant afg_core juce::juce_audio_utils juce::juce_recommended_config_flags)

    juce_add_console_app(AbbassyConnectorTest PRODUCT_NAME "AbbassyConnectorTest")
    target_sources(AbbassyConnectorTest PRIVATE Tests/connector_test.cpp)
    target_include_directories(AbbassyConnectorTest PRIVATE Source)
    target_compile_definitions(AbbassyConnectorTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(AbbassyConnectorTest PRIVATE AbbassyConnector afg_core juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
