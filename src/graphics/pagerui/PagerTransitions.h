// Screen-change animations. Each composes one frame from the old picture and the new one.
#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{

enum class Trans : uint8_t {
    None,
    Forward, // channel change: the old picture tears into static, the new one rolls in
    Back,    // rewind: the picture rolls up through tracking bands, the old one rolls back down
    Unlock,  // the hot dog sprints across, dragging the new screen in behind it
    Lock,    // the hot dog drops in; the shockwave stamps out the new screen
};

uint32_t transitionMs(Trans t);

// Writes frame p (0..1) into g, whose 16-bit buffer is WIDTH x HEIGHT. from and to are the old and
// new pictures in the same format. elapsed is ms since the start, frame counts frames drawn.
void composeTransition(Trans t, lgfx::LGFX_Sprite &g, const uint16_t *from, const uint16_t *to, float p, uint32_t elapsed,
                       uint32_t frame);

} // namespace pagerui
