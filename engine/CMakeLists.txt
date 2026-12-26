# SPDX-License-Identifier: AGPL-3.0-only
add_library(confine_engine STATIC ParamTable.cpp ParamTable.h Engine.cpp Engine.h Network.cpp Network.h FdnMatrix.h Ramp.h Shelf.h Diffuser.h PreDelay.h Cut.h Modulation.h Swell.h Ceiling.h Transformer.h Tempo.h Shimmer.h Ducker.h)
target_include_directories(confine_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(confine_engine PUBLIC cxx_std_20)
set_target_properties(confine_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
confine_enable_warnings(confine_engine)
