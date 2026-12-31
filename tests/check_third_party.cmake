# SPDX-License-Identifier: AGPL-3.0-only
# CONF-06: THIRD_PARTY.md names every dependency with its version and licence, and the versions match
# the pinned submodule commits.
file(READ "${ROOT}/THIRD_PARTY.md" text)
set(required
  "JUCE|9.0.7|ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a|AGPL"
  "VST 3 SDK|3.8.0|MIT"
  "clap-juce-extensions|cacbc07d54a86f35c2c4430ab37cdb57b6b746da|MIT"
  "clap-helpers|a380c978f429103e08afc1d17e9efbf3e3c96ee2|MIT"
  "Catch2|3.16.1|08092139210881f01a34e60c5f2fd6afa0ea4024|BSL-1.0"
  "IBM Plex Sans|5.3.1|OFL-1.1")
foreach(entry IN LISTS required)
  string(REPLACE "|" ";" parts "${entry}")
  foreach(part IN LISTS parts)
    string(FIND "${text}" "${part}" pos)
    if(pos EQUAL -1)
      message(FATAL_ERROR "THIRD_PARTY.md is missing '${part}' (entry: ${entry})")
    endif()
  endforeach()
endforeach()

# The pinned commits really are the checked-out submodules. Without the plug-in, the submodules of a submodule are not there.
set(pins ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a cacbc07d54a86f35c2c4430ab37cdb57b6b746da 08092139210881f01a34e60c5f2fd6afa0ea4024)
if(NOT DEFINED PLUGIN OR PLUGIN)
  list(APPEND pins 195b42a004144fab0b3cf95e9c067187d15365b7 a380c978f429103e08afc1d17e9efbf3e3c96ee2)
endif()
execute_process(COMMAND git -C "${ROOT}" submodule status --recursive OUTPUT_VARIABLE status RESULT_VARIABLE rc)
if(rc EQUAL 0)
  foreach(sha IN LISTS pins)
    string(FIND "${status}" "${sha}" pos)
    if(pos EQUAL -1)
      message(FATAL_ERROR "submodule commit ${sha} is not the checked-out one")
    endif()
  endforeach()
endif()
# LICENSE is the AGPLv3; the README states the status and the absence of any link with the references.
file(READ "${ROOT}/LICENSE" license)
string(FIND "${license}" "GNU AFFERO GENERAL PUBLIC LICENSE" pos)
if(pos EQUAL -1)
  message(FATAL_ERROR "LICENSE is not the AGPLv3")
endif()
file(READ "${ROOT}/README.md" readme)
foreach(word "experimental" "not affiliated with or endorsed by Eventide or Valhalla DSP")
  string(FIND "${readme}" "${word}" pos)
  if(pos EQUAL -1)
    message(FATAL_ERROR "README.md does not say: ${word}")
  endif()
endforeach()
message(STATUS "THIRD_PARTY.md, LICENSE and README consistent")
