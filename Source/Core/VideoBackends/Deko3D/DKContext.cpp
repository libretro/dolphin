// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoBackends/Deko3D/DKContext.h"

#include "Common/Logging/Log.h"

#include "VideoBackends/Deko3D/Constants.h"
#include "VideoBackends/Deko3D/DKMemoryTracker.h"

namespace Deko3D
{
std::unique_ptr<DKContext> g_dk_context;

DKContext::~DKContext() = default;

std::unique_ptr<DKContext> DKContext::Create()
{
  auto context = std::unique_ptr<DKContext>(new DKContext());
  if (!context->Initialize(nullptr))
    return nullptr;
  return context;
}

std::unique_ptr<DKContext> DKContext::CreateFromExternalDevice(DkDevice device)
{
  if (!device)
    return nullptr;
  auto context = std::unique_ptr<DKContext>(new DKContext());
  if (!context->Initialize(device))
    return nullptr;
  return context;
}

bool DKContext::Initialize(DkDevice external_device)
{
  if (external_device)
  {
    m_external_device = external_device;
  }
  else
  {
    m_device = dk::DeviceMaker{}
                   .setCbDebug(&DKContext::DebugCallback)
                   .setFlags(DkDeviceFlags_DepthZeroToOne | DkDeviceFlags_OriginUpperLeft)
                   .create();
    if (!m_device)
    {
      ERROR_LOG_FMT(VIDEO, "deko3d: failed to create device");
      return false;
    }
  }

  m_queue = dk::QueueMaker{GetDevice()}
                .setFlags(DkQueueFlags_Graphics | DkQueueFlags_Compute)
                .setPerWarpScratchMemorySize(PER_WARP_SCRATCH_MEMORY_SIZE)
                .create();
  if (!m_queue)
  {
    ERROR_LOG_FMT(VIDEO, "deko3d: failed to create queue");
    return false;
  }

  return true;
}

void DKContext::WaitIdle()
{
  if (m_queue)
    m_queue.waitIdle();
}

void DKContext::DebugCallback(void*, const char* context, DkResult result, const char* message)
{
  if (result == DkResult_Success)
    WARN_LOG_FMT(VIDEO, "deko3d [{}]: {}", context, message);
  else
    ERROR_LOG_FMT(VIDEO, "deko3d error [{}] (result {}): {}", context, static_cast<int>(result),
                  message);

  MemoryTracker::ReportFaultMessage(message);
}
}
