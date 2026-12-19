# SPDX-License-Identifier: AGPL-3.0-only
if(APPLE)
  add_test(NAME bundles_installed_and_signed
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_bundles.cmake)
endif()
