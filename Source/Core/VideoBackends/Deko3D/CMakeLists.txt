# Copyright 2026 Dolphin Emulator Project
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(videodeko3d
  Constants.h
  DKBackendInfo.cpp
  DKBoundingBox.cpp
  DKBoundingBox.h
  DKCommandBufferManager.cpp
  DKCommandBufferManager.h
  DKContext.cpp
  DKContext.h
  DKGfx.cpp
  DKGfx.h
  DKMain.cpp
  DKMemoryTracker.cpp
  DKMemoryTracker.h
  DKObjectCache.cpp
  DKObjectCache.h
  DKPerfQuery.cpp
  DKPerfQuery.h
  DKPipeline.cpp
  DKPipeline.h
  DKShader.cpp
  DKShader.h
  DKShaderCompiler.cpp
  DKShaderCompiler.h
  DKStateTracker.cpp
  DKStateTracker.h
  DKStreamBuffer.cpp
  DKStreamBuffer.h
  DKSwapChain.cpp
  DKSwapChain.h
  DKTexture.cpp
  DKTexture.h
  DKVertexFormat.cpp
  DKVertexFormat.h
  DKVertexManager.cpp
  DKVertexManager.h
  VideoBackend.h
)

target_include_directories(videodeko3d PRIVATE
  ${CMAKE_SOURCE_DIR}/Externals/libretro-common/include
)

target_link_libraries(videodeko3d
PUBLIC
  common
  videocommon

PRIVATE
  deko3d
  uam2rt
)
