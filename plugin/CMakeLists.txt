# SPDX-License-Identifier: AGPL-3.0-only
# AU and the install-after-build step exist on macOS only.
set(CONFINE_FORMATS VST3)
set(CONFINE_COPY FALSE)
if(APPLE)
  list(APPEND CONFINE_FORMATS AU)
  set(CONFINE_COPY TRUE)
endif()

juce_add_plugin(Confine
  PRODUCT_NAME "Confine"
  COMPANY_NAME "Confine Project"
  BUNDLE_ID "org.confine.confine"
  PLUGIN_MANUFACTURER_CODE Cnfp
  PLUGIN_CODE Cnfn
  FORMATS ${CONFINE_FORMATS}
  VST3_CATEGORIES Fx Reverb
  AU_MAIN_TYPE kAudioUnitType_Effect
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD ${CONFINE_COPY}
  VST3_AUTO_MANIFEST FALSE)

# Parameter access, presets and compare (J3).
set(CONFINE_PLUGIN_STATE_FILES
  ParameterSet.cpp ParameterSet.h
  PresetFile.cpp PresetFile.h
  PresetStore.cpp PresetStore.h
  FactoryPresets.cpp FactoryPresets.h
  EditHistory.cpp EditHistory.h
  CompareSlots.cpp CompareSlots.h)
list(TRANSFORM CONFINE_PLUGIN_STATE_FILES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE CONFINE_PLUGIN_STATE_SOURCES)
set(CONFINE_PLUGIN_STATE_SOURCES ${CONFINE_PLUGIN_STATE_SOURCES} PARENT_SCOPE)

# Shared with the plug-in tests, which compile them without the plug-in wrappers.
set(CONFINE_PLUGIN_CORE_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor.h
  ${CMAKE_CURRENT_SOURCE_DIR}/Parameters.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/Parameters.h
  ${CONFINE_PLUGIN_STATE_SOURCES}
  PARENT_SCOPE)

target_sources(Confine PRIVATE
  PluginProcessor.cpp
  PluginProcessor.h
  Parameters.cpp
  Parameters.h
  PluginEntry.cpp
  ${CONFINE_PLUGIN_STATE_SOURCES}
  ${CONFINE_UI_SOURCES})
target_include_directories(Confine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/ui)

target_compile_definitions(Confine PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Confine
  PRIVATE
    confine_engine
    confine_fonts
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

clap_juce_extensions_plugin(TARGET Confine
  CLAP_ID "org.confine.confine"
  CLAP_FEATURES audio-effect reverb stereo)

confine_enable_source_warnings(PluginProcessor.cpp Parameters.cpp PluginEntry.cpp
  ${CONFINE_PLUGIN_STATE_SOURCES} ${CONFINE_UI_SOURCES})
# Warnings inside JUCE headers are not ours to fix (GCC -Wconversion fails on juce_UMPUtils.h).
target_include_directories(Confine SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/libs/JUCE/modules
  # Same for the CLAP headers that PluginProcessor.h pulls in.
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/include
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap/include
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap-helpers/include)
include(${CMAKE_SOURCE_DIR}/cmake/ConfineSign.cmake)
if(APPLE)
  confine_adhoc_sign(Confine_All Confine_CLAP)
endif()
