// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoBackends/Deko3D/DKSwapChain.h"

#include <algorithm>
#include <libretro_deko3d.h>

#include "Common/Align.h"
#include "Common/Logging/Log.h"
#include "DolphinLibretro/Common/Globals.h"

#include "VideoBackends/Deko3D/DKContext.h"
#include "VideoBackends/Deko3D/DKMemoryTracker.h"
#include "VideoBackends/Deko3D/DKTexture.h"

#include "VideoCommon/TextureConfig.h"

namespace Deko3D
{
DKSwapChain::~DKSwapChain()
{
  Destroy();
}

std::unique_ptr<DKSwapChain> DKSwapChain::Create(const retro_hw_render_interface_deko3d* iface,
                                                 u32 width, u32 height)
{
  if (!iface || !iface->device || width == 0 || height == 0)
  {
    ERROR_LOG_FMT(VIDEO, "deko3d: invalid libretro swapchain parameters ({}x{})", width, height);
    return nullptr;
  }

  auto swap_chain = std::make_unique<DKSwapChain>();
  swap_chain->m_iface = iface;
  swap_chain->m_width = width;
  swap_chain->m_height = height;
  if (!swap_chain->Initialize())
    return nullptr;
  return swap_chain;
}

bool DKSwapChain::Initialize()
{
  DkDevice device = g_dk_context->GetDevice();

  const u32 sync_mask = m_iface->get_sync_index_mask(m_iface->handle);
  u32 max_index = 0;
  for (u32 i = 0; i < MAX_IMAGES; ++i)
  {
    if (sync_mask & (1u << i))
      max_index = i;
  }
  m_num_images = std::clamp(max_index + 1, 1u, MAX_IMAGES);

  dk::ImageLayout layout;
  // libretro_deko3d.h requires DkImageFlags_Usage2DEngine on images handed to set_image().
  constexpr u32 SWAPCHAIN_FLAGS = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
  dk::ImageLayoutMaker{device}
      .setFlags(SWAPCHAIN_FLAGS)
      .setFormat(FORMAT)
      .setDimensions(m_width, m_height)
      .initialize(layout);

  const u64 image_size = layout.getSize();
  const u32 image_align = layout.getAlignment();
  const u64 aligned_size = Common::AlignUp(image_size, image_align);

  m_image_memblock =
      dk::MemBlockMaker{device, static_cast<u32>(Common::AlignUp(aligned_size * m_num_images,
                                                                 DK_MEMBLOCK_ALIGNMENT))}
          .setFlags(DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image)
          .create();
  if (!m_image_memblock)
  {
    ERROR_LOG_FMT(VIDEO, "deko3d: failed to allocate swapchain image memory");
    return false;
  }

  const TextureConfig config(m_width, m_height, 1, 1, 1, GetTextureFormat(),
                             AbstractTextureFlag_RenderTarget, AbstractTextureType::Texture_2D);

  for (u32 i = 0; i < m_num_images; ++i)
  {
    m_images[i].initialize(layout, m_image_memblock, static_cast<u32>(aligned_size * i));

    MemoryTracker::Register(dkImageGetGpuAddr(&m_images[i]), image_size,
                            fmt::format("swapchain image {}", i));

    m_textures[i] = DKTexture::CreateAdopted(config, layout, m_images[i]);
    m_framebuffers[i] = DKFramebuffer::Create(m_textures[i].get(), nullptr, {});
    if (!m_framebuffers[i])
    {
      ERROR_LOG_FMT(VIDEO, "deko3d: failed to wrap swapchain image {} in a framebuffer", i);
      return false;
    }
  }

  return true;
}

void DKSwapChain::Destroy()
{
  if (m_iface)
  {
    m_iface->wait_sync_index(m_iface->handle);
    m_iface->set_image(m_iface->handle, nullptr, nullptr);
  }
  if (g_dk_context)
    g_dk_context->WaitIdle();
  for (u32 i = 0; i < m_num_images; ++i)
    MemoryTracker::Unregister(dkImageGetGpuAddr(&m_images[i]));
  for (auto& framebuffer : m_framebuffers)
    framebuffer.reset();
  for (auto& texture : m_textures)
    texture.reset();
  m_image_memblock = nullptr;
  m_num_images = 0;
}

int DKSwapChain::Acquire()
{
  if (!m_iface || m_num_images == 0)
    return -1;

  m_iface->wait_sync_index(m_iface->handle);
  const u32 idx = m_iface->get_sync_index(m_iface->handle);
  if (idx >= m_num_images)
  {
    ERROR_LOG_FMT(VIDEO, "deko3d: frontend returned sync index {} >= {}", idx, m_num_images);
    return -1;
  }
  return static_cast<int>(idx);
}

void DKSwapChain::Present(int slot, const DkFence* acquire_fence)
{
  if (!m_iface || slot < 0 || static_cast<u32>(slot) >= m_num_images)
    return;

  retro_deko3d_image img = {};
  img.image = &m_images[slot];
  img.x = 0;
  img.y = 0;
  img.width = m_width;
  img.height = m_height;
  img.image_width = m_width;
  img.image_height = m_height;

  m_iface->set_image(m_iface->handle, &img, acquire_fence);
  Libretro::Video::video_cb(RETRO_HW_FRAME_BUFFER_VALID, m_width, m_height, 0);
}

void DKSwapChain::SetVSync(bool)
{
  // Libretro frontend controls presentation timing / vsync.
}

bool DKSwapChain::Recreate(u32 width, u32 height)
{
  Destroy();
  m_width = width;
  m_height = height;
  return Initialize();
}
}
