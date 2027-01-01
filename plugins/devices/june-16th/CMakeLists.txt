cmake_minimum_required(VERSION 3.22)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" ANALOG_VERSION LIMIT_COUNT 1)
string(STRIP "${ANALOG_VERSION}" ANALOG_VERSION)

project(june_16th_plugin VERSION ${ANALOG_VERSION} LANGUAGES C CXX)

# JUCE is used under its AGPLv3 terms, so this plugin is AGPLv3 too.
set(JUCE_DIR "$ENV{JUCE_DIR}" CACHE PATH "Path to a JUCE checkout")
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE was not found. Set the JUCE_DIR environment variable or -DJUCE_DIR=<path>.")
endif()

# The repository that holds core/ and plugins/common/ (this one, or the framework submodule of a
# published plugin, whose top-level CMakeLists.txt sets these two paths).
if(NOT DEFINED ANALOG_FRAMEWORK_DIR)
    get_filename_component(ANALOG_FRAMEWORK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
endif()
if(NOT DEFINED ANALOG_CLAP_JUCE_EXTENSIONS_DIR)
    set(ANALOG_CLAP_JUCE_EXTENSIONS_DIR "${ANALOG_FRAMEWORK_DIR}/third_party/clap-juce-extensions")
endif()
set(ANALOG_SHELL_DIR "${ANALOG_FRAMEWORK_DIR}/plugins/common/shell")

# This plugin offers up to 4x, live and offline; must come before shared_dsp is added.
set(ANALOG_MAX_OVERSAMPLING 4)

add_subdirectory("${JUCE_DIR}" juce)
if(NOT TARGET analog::core)
    add_subdirectory("${ANALOG_FRAMEWORK_DIR}/core" core)
endif()
add_subdirectory("${ANALOG_FRAMEWORK_DIR}/plugins/common/dsp" shared_dsp)
add_subdirectory("${ANALOG_FRAMEWORK_DIR}/plugins/common/ui" ui_shared)
add_subdirectory("${ANALOG_CLAP_JUCE_EXTENSIONS_DIR}" clap-juce-extensions EXCLUDE_FROM_ALL)

file(STRINGS "${ANALOG_SHELL_DIR}/settings/UserSettings.h" COMPANY_NAME_LINE
     REGEX "companyName = \"")
string(REGEX REPLACE ".*companyName = \"([^\"]+)\".*" "\\1" COMPANY_NAME "${COMPANY_NAME_LINE}")

# VST3 and CLAP build everywhere; AU only on macOS; AAX only if Avid's AAX SDK is supplied.
set(PLUGIN_FORMATS VST3)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()
set(AAX_SDK_PATH "$ENV{AAX_SDK_PATH}" CACHE PATH "Path to the Avid AAX SDK (optional)")
if(AAX_SDK_PATH AND EXISTS "${AAX_SDK_PATH}")
    juce_set_aax_sdk_path("${AAX_SDK_PATH}")
    list(APPEND PLUGIN_FORMATS AAX)
else()
    message(STATUS "AAX_SDK_PATH not set: AAX is not built")
endif()

juce_add_plugin(june_16th_plugin
    PRODUCT_NAME "ASP June-16th Chorus"
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "${COMPANY_NAME}"
    COMPANY_COPYRIGHT "© 2026 ClouDSP. Free software under the GNU AGPL v3."
    DESCRIPTION "A stereo chorus modelled on the built-in chorus circuit of a classic analog synthesizer: three modes and its own noise and gate, with oversampling, A/B compare and dry/wet mix."
    BUNDLE_ID com.cloudsp.june-16th
    AAX_IDENTIFIER com.cloudsp.june-16th
    LV2URI "https://cloudsp.com/plugins/june-16th"
    PLUGIN_MANUFACTURER_CODE Clds
    PLUGIN_CODE Jn16
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon/icon.png"
    FORMATS ${PLUGIN_FORMATS} Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Modulation
    AAX_CATEGORY AAX_ePlugInCategory_Modulation)

# Preview window only: built on request, never by a normal build.
set_target_properties(june_16th_plugin_Standalone PROPERTIES EXCLUDE_FROM_ALL TRUE)

# Factory presets, one category per subfolder; names must be unique across folders.
file(GLOB_RECURSE JUNE_16TH_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.aspreset")
juce_add_binary_data(june_16th_preset_data
    HEADER_NAME June16thPresetData.h
    NAMESPACE June16thPresetData
    SOURCES ${JUNE_16TH_PRESETS})
set_target_properties(june_16th_preset_data PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_binary_data(june_16th_loading
    HEADER_NAME LoadingData.h
    NAMESPACE LoadingData
    SOURCES ui/generated/loading_placeholder.png ui/generated/loading_placeholder.bmp)
set_target_properties(june_16th_loading PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_binary_data(june_16th_art
    HEADER_NAME June16thArtData.h
    NAMESPACE June16thArtData
    SOURCES
        ui/generated/backplate.svg
        artwork/flat-minimal/svg/button1.svg
        artwork/flat-minimal/svg/button2.svg
        artwork/flat-minimal/svg/button3.svg
        artwork/flat-minimal/svg/button1_pressed.svg
        artwork/flat-minimal/svg/button2_pressed.svg
        artwork/flat-minimal/svg/button3_pressed.svg
        artwork/flat-minimal/svg/Fader.svg
        artwork/flat-minimal/svg/switch.svg
        artwork/flat-minimal/svg/led_off.svg
        artwork/flat-minimal/svg/led_on.svg)
set_target_properties(june_16th_art PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(june_16th_plugin PRIVATE
    PluginProcessor.cpp PluginProcessor.h
    PluginEditor.cpp PluginEditor.h
    ui/June16thArt.cpp ui/June16thArt.h
    ui/June16thControls.cpp ui/June16thControls.h
    ui/June16thFaceplate.cpp ui/June16thFaceplate.h
    ParameterLayout.cpp ParameterLayout.h
    Oversampling.cpp Oversampling.h
    AbAdapter.h
    EarlyLoadingCover.cpp EarlyLoadingCover.h
    LoadingPlaceholder.cpp LoadingPlaceholder.h
    parameters/FactoryPresets.cpp parameters/FactoryPresets.h
    parameters/FactoryPresetHistory.h
    ${ANALOG_SHELL_DIR}/parameters/ShortNamedParameter.h
    ${ANALOG_SHELL_DIR}/parameters/ParameterText.cpp ${ANALOG_SHELL_DIR}/parameters/ParameterText.h
    ${ANALOG_SHELL_DIR}/oversampling/OversamplingState.h
    ${ANALOG_SHELL_DIR}/presets/PresetManager.cpp ${ANALOG_SHELL_DIR}/presets/PresetManager.h
    ${ANALOG_SHELL_DIR}/settings/UserSettings.cpp ${ANALOG_SHELL_DIR}/settings/UserSettings.h
    ${ANALOG_SHELL_DIR}/settings/StartupDefaults.cpp ${ANALOG_SHELL_DIR}/settings/StartupDefaults.h
    ${ANALOG_SHELL_DIR}/abcompare/AbCompare.cpp ${ANALOG_SHELL_DIR}/abcompare/AbCompare.h)
target_include_directories(june_16th_plugin PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/ui
    ${ANALOG_SHELL_DIR}
    ${ANALOG_SHELL_DIR}/presets
    ${ANALOG_SHELL_DIR}/abcompare
    ${ANALOG_SHELL_DIR}/settings
    ${ANALOG_FRAMEWORK_DIR}/plugins/common/ui)

target_compile_definitions(june_16th_plugin PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=$<PLATFORM_ID:Linux> JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(june_16th_plugin PRIVATE
    analog::core
    analog::shared_dsp
    analog_ui_shared
    june_16th_art
    june_16th_loading
    june_16th_preset_data
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

clap_juce_extensions_plugin(TARGET june_16th_plugin
    CLAP_ID "com.cloudsp.june-16th"
    CLAP_FEATURES audio-effect chorus)
