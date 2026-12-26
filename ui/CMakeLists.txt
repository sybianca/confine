# SPDX-License-Identifier: AGPL-3.0-only
# The interface sources, compiled into the plug-in and into confine_ui_tests (never a library: JUCE
# modules are built inside each target). Paths are absolute so that any directory can use the list.
set(CONFINE_UI_FILES
  Theme.h Strings.h Layout.h Context.h Control.h
  Fonts.h Fonts.cpp
  Knob.h Knob.cpp
  ToggleButton.h ToggleButton.cpp
  SyncButton.h DuckMeter.cpp DuckMeter.h SourceSwitch.cpp SourceSwitch.h SyncButton.cpp
  ControlGesture.h ControlGesture.cpp
  ValueEntry.h ValueEntry.cpp
  Accessibility.h Accessibility.cpp
  MainView.h MainView.cpp
  Editor.h Editor.cpp
  ResponseModel.h ResponseModel.cpp
  ZoneModel.h ZoneModel.cpp
  ResponseWorker.h ResponseWorker.cpp
  ResponseView.h ResponseView.cpp
  HelpBar.h HelpBar.cpp
  PresetBar.h PresetBar.cpp
  PresetBrowser.h PresetBrowser.cpp
  CompareBar.h CompareBar.cpp)
list(TRANSFORM CONFINE_UI_FILES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE CONFINE_UI_SOURCES)
set(CONFINE_UI_SOURCES ${CONFINE_UI_SOURCES} PARENT_SCOPE)

# IBM Plex Sans 2.0.0, OFL-1.1 (THIRD_PARTY.md).
juce_add_binary_data(confine_fonts
  HEADER_NAME ConfineFontData.h
  NAMESPACE fontdata
  SOURCES fonts/IBMPlexSans-Regular.ttf fonts/IBMPlexSans-SemiBold.ttf)
set_target_properties(confine_fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
