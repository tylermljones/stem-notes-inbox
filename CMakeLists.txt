cmake_minimum_required(VERSION 3.22)
project(STEM_NOTES_INBOX VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is fetched at configure time. To use a local copy instead (faster), configure with
# -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# ---- The plugin ----
juce_add_plugin(StemNotesInbox
    COMPANY_NAME "jnsy studio"
    BUNDLE_ID studio.jnsy.stemnotesinbox
    PLUGIN_MANUFACTURER_CODE Jnsy
    PLUGIN_CODE Snib
    FORMATS VST3
    PRODUCT_NAME "Stem Notes Inbox"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Tools
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Monocypher (third_party/monocypher): the lock for live links. One C file, public domain / BSD.
add_library(monocypher STATIC third_party/monocypher/monocypher.c)
set_target_properties(monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Linux needs curl for https; Windows and macOS use the system's own networking.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(STEMNOTES_CURL 1)
else()
    set(STEMNOTES_CURL 0)
endif()

target_sources(StemNotesInbox PRIVATE
    src/NotesModel.cpp
    src/LiveLink.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(StemNotesInbox PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=${STEMNOTES_CURL}
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(StemNotesInbox
    PRIVATE juce::juce_audio_utils juce::juce_cryptography monocypher
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- Unit tests for the notes model (no audio, no UI) ----
juce_add_console_app(NotesTests PRODUCT_NAME "NotesTests" NEEDS_CURL TRUE)
target_sources(NotesTests PRIVATE src/NotesModel.cpp src/LiveLink.cpp tests/NotesTests.cpp)
target_compile_definitions(NotesTests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=${STEMNOTES_CURL}
    FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(NotesTests
    PRIVATE juce::juce_core juce::juce_cryptography monocypher
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ---- A tiny stand-in host: loads the built .vst3 and checks it (see tests/HostCheck.cpp) ----
juce_add_console_app(HostCheck PRODUCT_NAME "HostCheck" NEEDS_CURL TRUE)
target_sources(HostCheck PRIVATE tests/HostCheck.cpp src/NotesModel.cpp src/LiveLink.cpp src/PluginProcessor.cpp src/PluginEditor.cpp)
target_compile_definitions(HostCheck PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=${STEMNOTES_CURL}
    FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(HostCheck
    PRIVATE juce::juce_audio_utils juce::juce_cryptography monocypher
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
