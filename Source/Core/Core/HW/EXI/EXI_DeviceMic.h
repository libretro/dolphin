// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <mutex>

#include "AudioCommon/Microphone.h"
#include "Common/CommonTypes.h"
#include "Core/HW/EXI/EXI_Device.h"

struct cubeb;
struct cubeb_stream;

namespace ExpansionInterface
{
class GameCubeMicState final : public AudioCommon::MicrophoneState
{
public:
  static constexpr u32 DEFAULT_SAMPLING_RATE = 11025;
  static constexpr u32 RING_BASE = 32;
  static constexpr u32 SAMPLE_SIZE = sizeof(s16);

  bool IsSampleOn() const override;
  bool IsMuted() const override;
  u32 GetDefaultSamplingRate() const override;
  void SyncSamplingState();

  u32 GetSampleRate() const;
  u32 GetBufferSize() const;
  u32 GetBufferSizeSamples() const;

  struct Status
  {
    u16 out : 4;
    u16 id : 1;
    u16 button_unk : 3;
    u16 button : 1;
    u16 buff_ovrflw : 1;
    u16 gain : 1;
    u16 sample_rate : 2;
    u16 buff_size : 2;
    u16 is_active : 1;
  };

  Status status{};

private:
  std::atomic_bool m_sampling_enabled{false};
};

class CEXIMic : public IEXIDevice
{
public:
  CEXIMic(Core::System& system, const int index);
  ~CEXIMic() override;
  void SetCS(int cs) override;
  bool IsInterruptSet() override;
  bool IsPresent() const override;

#ifdef __LIBRETRO__
  void PollLibretroMic();
#endif

private:
  static constexpr std::array<u8, 5> EXI_ID{0, 0x0a, 0, 0, 0};

  enum
  {
    cmdID = 0x00,
    cmdGetStatus = 0x40,
    cmdSetStatus = 0x80,
    cmdGetBuffer = 0x20,
    cmdReset = 0xFF,
  };

  int m_slot;

  u32 m_position = 0;
  int m_command = 0;

  void TransferByte(u8& byte) override;

  // 64 is the max size, can be 16 or 32 as well
  std::size_t m_ring_pos = 0;
  std::array<u8, 64 * GameCubeMicState::SAMPLE_SIZE> m_ring_buffer{};

  // 0 to disable interrupts, else it will be checked against current CPU ticks
  // to determine if interrupt should be raised
  u64 m_next_int_ticks = 0;
  void UpdateNextInterruptTicks();

  std::mutex m_ring_lock;

  // Status bits converted to sampling rate and buffer size.
  u32 m_sample_rate = GameCubeMicState::DEFAULT_SAMPLING_RATE;
  u32 m_buff_size = GameCubeMicState::RING_BASE;
  u32 m_buff_size_samples = m_buff_size / GameCubeMicState::SAMPLE_SIZE;

  GameCubeMicState m_sampler{};
  std::unique_ptr<AudioCommon::Microphone> m_microphone{};
};
}  // namespace ExpansionInterface
