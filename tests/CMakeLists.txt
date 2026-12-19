# SPDX-License-Identifier: AGPL-3.0-only
add_subdirectory(${CMAKE_SOURCE_DIR}/libs/Catch2 ${CMAKE_BINARY_DIR}/catch2 EXCLUDE_FROM_ALL)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/libs/Catch2/extras)
include(Catch)

if(APPLE)
  add_test(NAME bundles_installed_and_signed
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_bundles.cmake)
endif()

add_executable(confine_engine_tests engine/ParamTableTests.cpp)
target_link_libraries(confine_engine_tests PRIVATE confine_engine Catch2::Catch2WithMain)
confine_enable_warnings(confine_engine_tests)
catch_discover_tests(confine_engine_tests)

add_executable(confine_plugin_tests plugin/StateTests.cpp plugin/PassthroughTests.cpp ${CONFINE_PLUGIN_CORE_SOURCES})
target_include_directories(confine_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
target_compile_definitions(confine_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(confine_plugin_tests PRIVATE
  confine_engine juce::juce_audio_utils juce::juce_recommended_config_flags Catch2::Catch2WithMain)
catch_discover_tests(confine_plugin_tests)
