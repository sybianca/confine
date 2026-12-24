# SPDX-License-Identifier: AGPL-3.0-only
# CONF-06: every source file of the project carries the SPDX header in its first lines.
file(GLOB_RECURSE files RELATIVE "${ROOT}"
  "${ROOT}/engine/*" "${ROOT}/plugin/*" "${ROOT}/ui/*" "${ROOT}/tools/*" "${ROOT}/tests/*"
  "${ROOT}/cmake/*" "${ROOT}/scripts/*" "${ROOT}/.github/*" "${ROOT}/docs/prototype/*")
# A GLOB_RECURSE pattern without wildcard would search the whole tree, libs/ included.
list(APPEND files CMakeLists.txt)
set(checked 0)
set(missing "")
foreach(f IN LISTS files)
  if(NOT f MATCHES "\\.(c|cpp|h|hpp|mm|cmake|py|sh|yml)$" AND NOT f MATCHES "CMakeLists\\.txt$")
    continue()
  endif()
  file(STRINGS "${ROOT}/${f}" head LIMIT_COUNT 3)
  string(JOIN "\n" headText ${head})
  if(NOT headText MATCHES "SPDX-License-Identifier: AGPL-3\\.0-only")
    list(APPEND missing "${f}")
  endif()
  math(EXPR checked "${checked} + 1")
endforeach()
if(missing)
  string(JOIN "\n  " list ${missing})
  message(FATAL_ERROR "missing SPDX header in:\n  ${list}")
endif()
if(checked LESS 20)
  message(FATAL_ERROR "suspiciously few files checked: ${checked}")
endif()
message(STATUS "SPDX header present in ${checked} files")
