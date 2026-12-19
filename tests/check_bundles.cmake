# SPDX-License-Identifier: AGPL-3.0-only
# CONF-01: the three formats are installed in the user folders, universal, and ad hoc signed.
set(home "$ENV{HOME}/Library/Audio/Plug-Ins")
set(bundles
  "${home}/VST3/Confine.vst3|Contents/MacOS/Confine"
  "${home}/Components/Confine.component|Contents/MacOS/Confine"
  "${home}/CLAP/Confine.clap|Contents/MacOS/Confine")
foreach(entry IN LISTS bundles)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 bundle)
  list(GET parts 1 binary)
  if(NOT EXISTS "${bundle}/${binary}")
    message(FATAL_ERROR "missing: ${bundle}/${binary}")
  endif()
  execute_process(COMMAND lipo -archs "${bundle}/${binary}" OUTPUT_VARIABLE archs OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT archs MATCHES "arm64" OR NOT archs MATCHES "x86_64")
    message(FATAL_ERROR "${bundle} is not universal: ${archs}")
  endif()
  execute_process(COMMAND codesign --verify --deep --strict "${bundle}" RESULT_VARIABLE rc ERROR_VARIABLE err)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${bundle} signature invalid: ${err}")
  endif()
  message(STATUS "ok: ${bundle} (${archs})")
endforeach()
