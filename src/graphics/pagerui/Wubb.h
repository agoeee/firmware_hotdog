// The Wubb dancer: hands on knees doing "the McDonald's", his wubb clipped at the hip and swinging.
#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{
// (x, ground) is the spot between his feet. excited: dances double time (unread messages).
void drawWubb(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited);
} // namespace pagerui
