// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>

#include <drako3d.hpp>

#include "Common/CommonTypes.h"

namespace Deko3D
{
class DKContext
{
public:
  ~DKContext();

  static std::unique_ptr<DKContext> Create();
  static std::unique_ptr<DKContext> CreateFromExternalDevice(DkDevice device);

  DkDevice GetDevice() const { return m_external_device ? m_external_device : static_cast<DkDevice>(m_device); }
  dk::Queue GetGraphicsQueue() const { return m_queue; }

  void WaitIdle();

private:
  DKContext() = default;
  bool Initialize(DkDevice external_device);

  static void DebugCallback(void* user_data, const char* context, DkResult result,
                            const char* message);

  dk::UniqueDevice m_device;
  DkDevice m_external_device = nullptr;
  dk::UniqueQueue m_queue;
};

extern std::unique_ptr<DKContext> g_dk_context;
}
