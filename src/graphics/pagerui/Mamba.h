// The black mamba: a sleek snake in round shades with an afro.
#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{
// Draws her slithering on the ground line, head raised, facing right. x is her middle.
// excited: rears up, afro bouncing, tongue out.
void drawMamba(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited);
} // namespace pagerui
