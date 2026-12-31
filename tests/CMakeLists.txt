# SPDX-License-Identifier: AGPL-3.0-only
add_subdirectory(${CMAKE_SOURCE_DIR}/libs/Catch2 ${CMAKE_BINARY_DIR}/catch2 EXCLUDE_FROM_ALL)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/libs/Catch2/extras)
include(Catch)

if(APPLE AND CONFINE_BUILD_PLUGIN)
  add_test(NAME bundles_installed_and_signed
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_bundles.cmake)
endif()

add_executable(confine_engine_tests engine/ParamTableTests.cpp engine/NetworkTests.cpp engine/DecayTests.cpp engine/ToneTests.cpp engine/ShelfTests.cpp engine/SweepTests.cpp engine/HeatTests.cpp engine/ShimmerTests.cpp engine/DiffusionTests.cpp engine/PreDelayTests.cpp engine/OutputStageTests.cpp engine/AutomationTests.cpp engine/ModulationTests.cpp engine/ShapeTests.cpp engine/FreezeTests.cpp engine/InfiniteTests.cpp engine/TempoTests.cpp engine/SleepTests.cpp engine/DuckTests.cpp)
# confine_render_lib: decay times are measured with the code confine-render uses.
target_link_libraries(confine_engine_tests PRIVATE confine_render_lib Catch2::Catch2WithMain)
confine_enable_warnings(confine_engine_tests)
# Tags become CTest labels: tools/quick-check.sh leaves out the tests tagged [slow].
catch_discover_tests(confine_engine_tests ADD_TAGS_AS_LABELS)

if(CONFINE_BUILD_PLUGIN)
add_executable(confine_plugin_tests plugin/Main.cpp plugin/StateTests.cpp plugin/PassthroughTests.cpp plugin/TempoTests.cpp plugin/RealtimeTests.cpp plugin/SidechainTests.cpp ${CONFINE_UI_SOURCES} ${CONFINE_PLUGIN_CORE_SOURCES})
target_include_directories(confine_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin ${CMAKE_SOURCE_DIR}/ui)
target_compile_definitions(confine_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(confine_plugin_tests PRIVATE
  confine_engine confine_fonts juce::juce_audio_utils juce::juce_recommended_config_flags clap_juce_extensions Catch2::Catch2)
# macOS: also watch malloc and the system locks, from whichever library calls them (ADR 0014).
if(APPLE)
  add_library(confine_rt_interpose SHARED plugin/rt_interpose.c)
  target_link_libraries(confine_plugin_tests PRIVATE confine_rt_interpose)
  target_compile_definitions(confine_plugin_tests PRIVATE CONFINE_RT_INTERPOSE=1)
endif()
catch_discover_tests(confine_plugin_tests)

# Interface, presets and history (J3): one file per lot.
set(CONFINE_UI_TEST_SOURCES
  ui/Main.cpp ui/FoundationTests.cpp ui/ControlsTests.cpp ui/GestureTests.cpp ui/WindowTests.cpp
  ui/ResponseTests.cpp ui/PresetTests.cpp ui/PresetLevelTests.cpp ui/HistoryTests.cpp)
add_executable(confine_ui_tests ${CONFINE_UI_TEST_SOURCES} ${CONFINE_UI_SOURCES} ${CONFINE_PLUGIN_CORE_SOURCES})
target_include_directories(confine_ui_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin ${CMAKE_SOURCE_DIR}/ui)
# Warnings inside JUCE headers are not ours to fix.
set(CONFINE_THIRD_PARTY_HEADERS ${CMAKE_SOURCE_DIR}/libs/JUCE/modules
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/include
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap/include
  ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap-helpers/include)
target_include_directories(confine_plugin_tests SYSTEM PRIVATE ${CONFINE_THIRD_PARTY_HEADERS})
target_include_directories(confine_ui_tests SYSTEM PRIVATE ${CONFINE_THIRD_PARTY_HEADERS})
target_compile_definitions(confine_ui_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(confine_ui_tests PRIVATE
  confine_engine confine_fonts juce::juce_audio_utils juce::juce_recommended_config_flags clap_juce_extensions Catch2::Catch2)
confine_enable_source_warnings(${CONFINE_UI_TEST_SOURCES} ${CONFINE_UI_SOURCES} ${CONFINE_PLUGIN_STATE_SOURCES})
catch_discover_tests(confine_ui_tests)
endif()

add_executable(confine_tools_tests tools/RenderTests.cpp)
target_link_libraries(confine_tools_tests PRIVATE confine_render_lib Catch2::Catch2WithMain)
target_compile_definitions(confine_tools_tests PRIVATE CONFINE_TEST_TMP_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp")
add_custom_command(TARGET confine_tools_tests PRE_BUILD COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tmp)
confine_enable_warnings(confine_tools_tests)
catch_discover_tests(confine_tools_tests ADD_TAGS_AS_LABELS)

add_test(NAME spdx_headers
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_spdx.cmake)

add_test(NAME third_party_listed
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -DPLUGIN=${CONFINE_BUILD_PLUGIN} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_third_party.cmake)
