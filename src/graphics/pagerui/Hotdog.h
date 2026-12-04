// The lock-screen mascot: a walking hot dog, drawn from primitives.
#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{

// (x, ground) is the spot between its feet. excited: hops and waves (unread messages).
void drawHotdog(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited);

} // namespace pagerui
