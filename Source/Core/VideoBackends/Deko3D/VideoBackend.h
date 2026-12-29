// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Common/Common.h"
#include "VideoCommon/VideoBackendBase.h"

#ifdef __SWITCH2__
#define DEKO3D_DISPLAY_NAME "Drako3D"
#else
#define DEKO3D_DISPLAY_NAME "Deko3D"
#endif

struct retro_hw_render_interface_deko3d;

namespace Deko3D
{
class VideoBackend : public VideoBackendBase
{
public:
  bool Initialize(const WindowSystemInfo& wsi) override;
  bool InitializeLibretro(const retro_hw_render_interface_deko3d* iface, u32 width, u32 height,
                          float scale);
  void Shutdown() override;

  std::string GetConfigName() const override { return CONFIG_NAME; }
  std::string GetDisplayName() const override { return DEKO3D_DISPLAY_NAME; }
  void InitBackendInfo(const WindowSystemInfo& wsi) override;

  static constexpr const char* CONFIG_NAME = "Deko3D";
};
}
