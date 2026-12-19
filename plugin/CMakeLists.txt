# SPDX-License-Identifier: AGPL-3.0-only
juce_add_plugin(Confine
  PRODUCT_NAME "Confine"
  COMPANY_NAME "Confine Project"
  BUNDLE_ID "org.confine.confine"
  PLUGIN_MANUFACTURER_CODE Cnfp
  PLUGIN_CODE Cnfn
  FORMATS VST3 AU
  VST3_CATEGORIES Fx Reverb
  AU_MAIN_TYPE kAudioUnitType_Effect
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD TRUE
  VST3_AUTO_MANIFEST FALSE)

# Shared with the plug-in tests, which compile them without the plug-in wrappers.
set(CONFINE_PLUGIN_CORE_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor.h
  ${CMAKE_CURRENT_SOURCE_DIR}/Parameters.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/Parameters.h
  PARENT_SCOPE)

target_sources(Confine PRIVATE
  PluginProcessor.cpp
  PluginProcessor.h
  Parameters.cpp
  Parameters.h
  PluginEntry.cpp)

target_compile_definitions(Confine PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Confine
  PRIVATE
    confine_engine
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

clap_juce_extensions_plugin(TARGET Confine
  CLAP_ID "org.confine.confine"
  CLAP_FEATURES audio-effect reverb stereo)

confine_enable_warnings(Confine)
include(${CMAKE_SOURCE_DIR}/cmake/ConfineSign.cmake)
confine_adhoc_sign(Confine_All Confine_CLAP)
