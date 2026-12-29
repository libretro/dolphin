// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <memory>

#include <drako3d.hpp>

#include "Common/CommonTypes.h"

#include "VideoCommon/TextureConfig.h"

struct retro_hw_render_interface_deko3d;

namespace Deko3D
{
class DKFramebuffer;
class DKTexture;

class DKSwapChain
{
public:
  static constexpr u32 MAX_IMAGES = 8;
  static constexpr DkImageFormat FORMAT = DkImageFormat_RGBA8_Unorm;

  ~DKSwapChain();

  static std::unique_ptr<DKSwapChain> Create(const retro_hw_render_interface_deko3d* iface,
                                             u32 width, u32 height);

  u32 GetWidth() const { return m_width; }
  u32 GetHeight() const { return m_height; }
  const dk::Image& GetImage(int slot) const { return m_images[slot]; }

  DKFramebuffer* GetFramebuffer(int slot) const { return m_framebuffers[slot].get(); }

  static AbstractTextureFormat GetTextureFormat() { return AbstractTextureFormat::RGBA8; }

  int Acquire();
  void Present(int slot, const DkFence* acquire_fence);
  void SetVSync(bool enabled);

  bool Recreate(u32 width, u32 height);

private:
  bool Initialize();
  void Destroy();

  const retro_hw_render_interface_deko3d* m_iface = nullptr;
  u32 m_num_images = 0;
  u32 m_width = 0;
  u32 m_height = 0;

  dk::UniqueMemBlock m_image_memblock;
  std::array<dk::Image, MAX_IMAGES> m_images;
  std::array<std::unique_ptr<DKTexture>, MAX_IMAGES> m_textures;
  std::array<std::unique_ptr<DKFramebuffer>, MAX_IMAGES> m_framebuffers;
};
}
