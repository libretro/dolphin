// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Common/MemoryUtil.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <malloc.h>
#include <mutex>
#include <kaihen.h>

#include "Common/MsgHandler.h"

namespace Common
{
namespace
{
struct CodeAllocation
{
  std::atomic<unsigned> state{0};
  std::atomic<uintptr_t> base{0};
  std::atomic<size_t> size{0};
  Jit code{};
  u64 generation = 0;
};

// Match the RO service's maximum number of live JIT mappings.
std::array<CodeAllocation, 512> s_code;

// Keeps an allocation from being closed while it is being published.
std::mutex s_jit_lock;

CodeAllocation* FindCode(void* ptr, size_t size)
{
  const auto address = reinterpret_cast<uintptr_t>(ptr);
  for (auto& allocation : s_code)
  {
    const auto base = allocation.base.load(std::memory_order_acquire);
    const auto capacity = allocation.size.load(std::memory_order_relaxed);
    if (base && address >= base && address - base <= capacity &&
        size <= capacity - (address - base))
      return &allocation;
  }
  return nullptr;
}

[[noreturn]] void JitFailure(const char* operation, Result result)
{
  // e.g. Switch 2 JIT allocation failed: 00004759
  PanicAlertFmt("Switch 2 JIT {} failed: {:08x}", operation, result);
  std::abort();
}

constexpr size_t MAX_PENDING_JIT_RANGES = 256;

struct PendingJitPublish
{
  CodeAllocation* allocation = nullptr;
  u64 generation = 0;
  unsigned depth = 0;
  size_t count = 0;
  KaihenJitRange ranges[MAX_PENDING_JIT_RANGES]{};
};

thread_local PendingJitPublish s_pending;

void SendRanges(CodeAllocation* allocation, u64 generation, KaihenJitRange* ranges, size_t count)
{
  if (!allocation || !ranges || !count)
    return;

  Result result = 0;
  {
    std::lock_guard lock(s_jit_lock);

    // Freed (and possibly reused) since these ranges were queued.
    if (allocation->generation != generation)
      return;

    auto& code = allocation->code;
    const size_t capacity = code.size;

    // Validate before merging, so offset + size can't overflow below.
    bool valid = true;
    for (size_t i = 0; i < count; ++i)
    {
      if (ranges[i].offset > capacity || ranges[i].size > capacity - ranges[i].offset)
      {
        valid = false;
        break;
      }
    }

    if (valid)
    {
      std::sort(ranges, ranges + count,
                [](const KaihenJitRange& a, const KaihenJitRange& b) { return a.offset < b.offset; });

      size_t merged = 0;
      for (size_t i = 1; i < count; ++i)
      {
        KaihenJitRange& last = ranges[merged];
        if (ranges[i].offset <= last.offset + last.size)
        {
          const u64 end = ranges[i].offset + ranges[i].size;
          if (end > last.offset + last.size)
            last.size = end - last.offset;
        }
        else
        {
          ranges[++merged] = ranges[i];
        }
      }
      count = merged + 1;

      if (code.type == JitType_CodeMemory)
      {
        for (size_t i = 0; i < count; ++i)
        {
          armDCacheFlush(static_cast<u8*>(code.rw_addr) + ranges[i].offset, ranges[i].size);
          armICacheInvalidate(static_cast<u8*>(code.rx_addr) + ranges[i].offset, ranges[i].size);
        }
      }
      else
      {
        // RO owns the writable alias; publish all merged ranges in one IPC call.
        result = kaihenJitPublishRanges(&code, ranges, count);
      }
    }
    else
    {
      result = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
  }

  // Reported after unlocking, so a panic alert doesn't stall other threads.
  if (R_FAILED(result))
    JitFailure("publication", result);
}

void FlushPending()
{
  if (s_pending.allocation && s_pending.count > 0)
    SendRanges(s_pending.allocation, s_pending.generation, s_pending.ranges, s_pending.count);
  s_pending.allocation = nullptr;
  s_pending.count = 0;
}
}

void* AllocateExecutableMemory(size_t size)
{
  for (auto& allocation : s_code)
  {
    unsigned expected = 0;

    if (!allocation.state.compare_exchange_strong(expected, 1, std::memory_order_acquire))
      continue;

    const Result result = jitCreate(&allocation.code, size);

    if (R_FAILED(result))
    {
      allocation.state.store(0, std::memory_order_release);
      JitFailure("allocation", result);
      break;
    }

    if (allocation.code.type != JitType_CodeMemory &&
        allocation.code.rw_addr == allocation.code.src_addr)
      JitFailure("persistent writable mapping", MAKERESULT(Module_Libnx, LibnxError_JitUnavailable));
    allocation.size.store(allocation.code.size, std::memory_order_relaxed);
    allocation.base.store(reinterpret_cast<uintptr_t>(allocation.code.rx_addr),
                          std::memory_order_release);

    return allocation.code.rx_addr;
  }

  JitFailure("allocation limit", MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
}

ptrdiff_t AllocateWritableRegionAndGetDiff(void* ptr, size_t size)
{
  auto* allocation = FindCode(ptr, size);

  if (!allocation)
    JitFailure("writable mapping lookup", MAKERESULT(Module_Libnx, LibnxError_BadInput));

  return static_cast<ptrdiff_t>(reinterpret_cast<uintptr_t>(allocation->code.rw_addr) -
                                reinterpret_cast<uintptr_t>(allocation->code.rx_addr));
}

void PublishExecutableMemory(void* ptr, size_t size)
{
  if (!size)
    return;

  CodeAllocation* allocation = nullptr;
  u64 generation = 0;
  size_t offset = 0;
  size_t capacity = 0;
  {
    std::lock_guard lock(s_jit_lock);
    allocation = FindCode(ptr, size);
    if (allocation)
    {
      generation = allocation->generation;
      offset =
          reinterpret_cast<uintptr_t>(ptr) - reinterpret_cast<uintptr_t>(allocation->code.rx_addr);
      capacity = allocation->code.size;
    }
  }

  if (!allocation)
    JitFailure("publication lookup", MAKERESULT(Module_Libnx, LibnxError_BadInput));

  if (offset + size > capacity)
    size = capacity - offset;

  if (s_pending.depth == 0)
  {
    KaihenJitRange range{offset, size};
    SendRanges(allocation, generation, &range, 1);
    return;
  }

  if ((s_pending.allocation &&
       (s_pending.allocation != allocation || s_pending.generation != generation)) ||
      s_pending.count == MAX_PENDING_JIT_RANGES)
  {
    FlushPending();
  }
  s_pending.allocation = allocation;
  s_pending.generation = generation;
  s_pending.ranges[s_pending.count++] = KaihenJitRange{offset, size};
}

void FreeWritableRegion(void*, size_t, ptrdiff_t)
{
  // jitClose releases both mappings together.
}

void FreeExecutableMemory(void* ptr, size_t size)
{
  if (!ptr)
    return;

  CodeAllocation* allocation = nullptr;
  Result result = 0;
  {
    std::lock_guard lock(s_jit_lock);
    allocation = FindCode(ptr, size);
    if (allocation)
    {
      if (s_pending.allocation == allocation)
      {
        s_pending.allocation = nullptr;
        s_pending.count = 0;
      }

      allocation->base.store(0, std::memory_order_release);
      result = jitClose(&allocation->code);

      if (R_SUCCEEDED(result))
      {
        ++allocation->generation;
        allocation->state.store(0, std::memory_order_release);
      }
    }
  }

  if (!allocation)
    JitFailure("release lookup", MAKERESULT(Module_Libnx, LibnxError_BadInput));

  if (R_FAILED(result))
    JitFailure("release", result);
}

void JITPageWriteEnableExecuteDisable()
{
  ++s_pending.depth;
}

void JITPageWriteDisableExecuteEnable()
{
  if (s_pending.depth == 0)
    JitFailure("write scope underflow", MAKERESULT(Module_Libnx, LibnxError_BadInput));

  if (--s_pending.depth == 0)
    FlushPending();
}

void* AllocateMemoryPages(size_t size)
{
  if (!size || size > SIZE_MAX - 0xfff)
    return nullptr;

  return memalign(0x1000, (size + 0xfff) & ~size_t{0xfff});
}

bool FreeMemoryPages(void* ptr, size_t size)
{
  if (!ptr)
    return true;

  if (R_FAILED(svcSetMemoryPermission(ptr, (size + 0xfff) & ~size_t{0xfff}, Perm_Rw)))
    return false;

  std::free(ptr);

  return true;
}
void* AllocateAlignedMemory(size_t size, size_t alignment) { return memalign(alignment, size); }
void FreeAlignedMemory(void* ptr) { std::free(ptr); }

bool ReadProtectMemory(void* ptr, size_t size)
{
  return R_SUCCEEDED(svcSetMemoryPermission(ptr, size, Perm_None));
}

bool WriteProtectMemory(void* ptr, size_t size, bool executable)
{
  if (executable)
    return FindCode(ptr, size) != nullptr;

  return R_SUCCEEDED(svcSetMemoryPermission(ptr, size, Perm_R));
}

bool UnWriteProtectMemory(void* ptr, size_t size, bool executable)
{
  if (executable)
    return FindCode(ptr, size) != nullptr;

  return R_SUCCEEDED(svcSetMemoryPermission(ptr, size, Perm_Rw));
}

size_t MemPhysical()
{
  u64 size = 0;
  svcGetInfo(&size, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);

  return size;
}
}  // namespace Common
