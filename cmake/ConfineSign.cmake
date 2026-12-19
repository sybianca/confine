# SPDX-License-Identifier: AGPL-3.0-only
# Local ad hoc signature of the installed bundles (macOS only). Runs after every format is built and
# installed, because the CLAP bundle is copied by its own target.
function(confine_adhoc_sign)
  if(NOT APPLE)
    return()
  endif()
  add_custom_target(confine_sign ALL
    COMMAND ${CMAKE_COMMAND}
            "-DBUNDLE_DIRS=$ENV{HOME}/Library/Audio/Plug-Ins/VST3/Confine.vst3\|$ENV{HOME}/Library/Audio/Plug-Ins/Components/Confine.component\|$ENV{HOME}/Library/Audio/Plug-Ins/CLAP/Confine.clap"
            -P ${CMAKE_SOURCE_DIR}/cmake/SignBundles.cmake
    VERBATIM)
  add_dependencies(confine_sign ${ARGN})
endfunction()
