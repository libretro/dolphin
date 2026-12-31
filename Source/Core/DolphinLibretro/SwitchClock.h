#pragma once

namespace Libretro::SwitchClock
{
// Sets the Switch 2's CPU clock to the supported rate nearest to mhz; 0 puts back the clock
// the game started with
void Apply(int mhz);
// The clock the game started with, on unload
void Restore();
}  // namespace Libretro::SwitchClock
