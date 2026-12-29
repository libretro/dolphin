# Copyright 2026 Dolphin Emulator Project
# SPDX-License-Identifier: GPL-2.0-or-later

set(_dkp "$ENV{DEVKITPRO}")
if(NOT _dkp)
  set(_dkp "/opt/devkitpro")
endif()

set(DEKO3D_INCLUDE_DIR "${_dkp}/libounce/include")
set(DEKO3D_LIB_DIR "${_dkp}/libounce/lib")
set(DEKO3D_DEBUG_LIBRARY "${DEKO3D_LIB_DIR}/libdrako3dd.a")
set(DEKO3D_RELEASE_LIBRARY "${DEKO3D_LIB_DIR}/libdrako3d.a")

set(UAM2RT_INCLUDE_DIR "${_dkp}/portlibs/switch2/include")
set(UAM2RT_LIBRARY "${_dkp}/portlibs/switch2/lib/libuam2rt.a")

set(_deko3d_missing "")
foreach(_f
        "${DEKO3D_INCLUDE_DIR}/drako3d.h"
        "${DEKO3D_INCLUDE_DIR}/drako3d.hpp"
        "${DEKO3D_DEBUG_LIBRARY}"
        "${DEKO3D_RELEASE_LIBRARY}"
        "${UAM2RT_INCLUDE_DIR}/uam2rt.h"
        "${UAM2RT_LIBRARY}")
  if(NOT EXISTS "${_f}")
    list(APPEND _deko3d_missing "${_f}")
  endif()
endforeach()

if(_deko3d_missing)
  string(REPLACE ";" "\n  " _deko3d_missing_pretty "${_deko3d_missing}")
  message(FATAL_ERROR "drako3d/uam2rt not found:\n  ${_deko3d_missing_pretty}")
endif()

add_library(deko3d INTERFACE)
target_include_directories(deko3d BEFORE INTERFACE "${CMAKE_SOURCE_DIR}/Source/Core/VideoBackends/Deko3D/Switch2")
target_include_directories(deko3d INTERFACE "${DEKO3D_INCLUDE_DIR}")
target_compile_definitions(deko3d INTERFACE DK_HPP_SUPPORT_VECTOR)

add_library(uam2rt INTERFACE)
target_include_directories(uam2rt INTERFACE "${UAM2RT_INCLUDE_DIR}")
target_link_libraries(uam2rt INTERFACE "${UAM2RT_LIBRARY}")
