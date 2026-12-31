// Switch 2: the console's CPU clock while a game runs (Core > Switch 2 CPU Clock).
// RetroArch has the same setting, but it stays at the console's stock clock unless the user
// changes it, and Dolphin wants more: 1.7 GHz gave Mario Kart Wii about 5 fps.
// The clock the game started with comes back when it is unloaded.

#include "DolphinLibretro/SwitchClock.h"

#include <switch.h>

#include "DolphinLibretro/Log.h"
#include "Common/Logging/Log.h"

namespace Libretro::SwitchClock
{
static bool s_open = false;
static u32 s_boot_hz = 0;
static u32 s_applied_hz = 0;

static bool GetRate(u32* hz)
{
  ClkrstSession session = {};
  if (R_FAILED(clkrstOpenSession(&session, PcvModuleId_CpuBus, 3)))
    return false;

  const bool ok = R_SUCCEEDED(clkrstGetClockRate(&session, hz));
  clkrstCloseSession(&session);
  return ok;
}

// The supported rate nearest to mhz (the list may be a range: min and max only)
static u32 Snap(u32 mhz)
{
  const u32 want = mhz * 1000000u;
  u32 rates[128];
  s32 count = 0;
  PcvClockRatesListType type{};
  ClkrstSession session = {};
  if (R_FAILED(clkrstOpenSession(&session, PcvModuleId_CpuBus, 3)))
    return want;

  const Result rc = clkrstGetPossibleClockRates(&session, rates, 128, &type, &count);
  clkrstCloseSession(&session);
  if (R_FAILED(rc) || count <= 0)
    return want;

  if (count > 128)
    count = 128;

  if (type == PcvClockRatesListType_Range && count >= 2)
    return want < rates[0] ? rates[0] : want > rates[1] ? rates[1] : want;

  u32 best = rates[0];
  for (s32 i = 1; i < count; i++)
  {
    const u32 d = rates[i] > want ? rates[i] - want : want - rates[i];
    const u32 db = best > want ? best - want : want - best;
    if (d < db)
      best = rates[i];
  }

  return best;
}

static void Set(u32 hz)
{
  if (!hz || hz == s_applied_hz)
    return;

  ClkrstSession session = {};
  if (R_FAILED(clkrstOpenSession(&session, PcvModuleId_CpuBus, 3)))
  {
    WARN_LOG_FMT(CORE, "Switch 2: could not open the CPU clock session");
    return;
  }

  if (R_SUCCEEDED(clkrstSetClockRate(&session, hz)))
  {
    s_applied_hz = hz;
    INFO_LOG_FMT(CORE, "Switch 2: CPU clock set to {} Hz", hz);
  }
  else
  {
    WARN_LOG_FMT(CORE, "Switch 2: could not set the CPU clock to {} Hz", hz);
  }

  clkrstCloseSession(&session);
}

void Apply(int mhz)
{
  if (!s_open)
  {
    if (R_FAILED(clkrstInitialize()))
      return;

    s_open = true;
    if (!GetRate(&s_boot_hz))
      s_boot_hz = 0;

    s_applied_hz = s_boot_hz;
  }

  // 0: the clock the game started with (RetroArch's own setting). A clock the user already
  // set as high (1.7 GHz is 1702400000 Hz) or higher is kept.
  u32 hz = mhz > 0 ? Snap(static_cast<u32>(mhz)) : s_boot_hz;
  if (hz < s_boot_hz)
    hz = s_boot_hz;

  Set(hz);
}

void Restore()
{
  if (!s_open)
    return;

  Set(s_boot_hz);
  clkrstExit();
  s_open = false;
  s_boot_hz = s_applied_hz = 0;
}
}  // namespace Libretro::SwitchClock
