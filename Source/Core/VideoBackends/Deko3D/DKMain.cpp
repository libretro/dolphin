// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoBackends/Deko3D/VideoBackend.h"

#include <libretro_deko3d.h>

#include "Common/MsgHandler.h"

#include "VideoBackends/Deko3D/DKBoundingBox.h"
#include "VideoBackends/Deko3D/DKCommandBufferManager.h"
#include "VideoBackends/Deko3D/DKContext.h"
#include "VideoBackends/Deko3D/DKGfx.h"
#include "VideoBackends/Deko3D/DKObjectCache.h"
#include "VideoBackends/Deko3D/DKPerfQuery.h"
#include "VideoBackends/Deko3D/DKShader.h"
#include "VideoBackends/Deko3D/DKShaderCompiler.h"
#include "VideoBackends/Deko3D/DKStateTracker.h"
#include "VideoBackends/Deko3D/DKSwapChain.h"
#include "VideoBackends/Deko3D/DKTexture.h"
#include "VideoBackends/Deko3D/DKVertexManager.h"

#include "VideoCommon/VideoCommon.h"
#include "VideoCommon/VideoConfig.h"

namespace Deko3D
{
bool VideoBackend::Initialize(const WindowSystemInfo&)
{
  PanicAlertFmt(DEKO3D_DISPLAY_NAME " requires the libretro hw render interface.");
  return false;
}

bool VideoBackend::InitializeLibretro(const retro_hw_render_interface_deko3d* iface, u32 width,
                                      u32 height, float scale)
{
  if (!iface || !iface->device)
  {
    PanicAlertFmt("Failed to obtain " DEKO3D_DISPLAY_NAME " device from libretro frontend.");
    return false;
  }

  g_dk_context = DKContext::CreateFromExternalDevice(iface->device);
  if (!g_dk_context)
  {
    PanicAlertFmt("Failed to create " DEKO3D_DISPLAY_NAME " queue.");
    return false;
  }

  g_dk_command_buffer_mgr = std::make_unique<DKCommandBufferManager>();
  if (!g_dk_command_buffer_mgr->Initialize())
  {
    PanicAlertFmt("Failed to create " DEKO3D_DISPLAY_NAME " command buffers.");
    Shutdown();
    return false;
  }

  g_dk_object_cache = DKObjectCache::Create();
  if (!g_dk_object_cache)
  {
    PanicAlertFmt("Failed to create the " DEKO3D_DISPLAY_NAME " object cache.");
    Shutdown();
    return false;
  }

  if (!DKStateTracker::CreateInstance())
  {
    PanicAlertFmt("Failed to create the " DEKO3D_DISPLAY_NAME " state tracker.");
    Shutdown();
    return false;
  }

  UpdateActiveConfig();
  ShaderCompiler::Initialize();

  auto swap_chain = DKSwapChain::Create(iface, width, height);
  if (!swap_chain)
  {
    PanicAlertFmt("Failed to create " DEKO3D_DISPLAY_NAME " swapchain.");
    Shutdown();
    return false;
  }

  auto gfx = std::make_unique<DKGfx>(std::move(swap_chain), scale);
  auto vertex_manager = std::make_unique<DKVertexManager>();
  auto perf_query = std::make_unique<DKPerfQuery>();
  auto bounding_box = std::make_unique<DKBoundingBox>();

  return InitializeShared(std::move(gfx), std::move(vertex_manager), std::move(perf_query),
                          std::move(bounding_box));
}

void VideoBackend::Shutdown()
{
  if (g_dk_context)
    g_dk_context->WaitIdle();

  ShutdownShared();
  ShaderCompiler::Shutdown();

  DKStateTracker::DestroyInstance();
  g_dk_object_cache.reset();
  g_dk_command_buffer_mgr.reset();
  DKShaderCode::ReleaseMemory();
  DKTexture::ReleaseMemory();
  g_dk_context.reset();
}
}
