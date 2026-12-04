#if defined(PAGER_UI)
#include "Hotdog.h"
#include <math.h>

namespace pagerui
{

void drawHotdog(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited)
{
    const uint32_t bun = g.color888(222, 160, 80);
    const uint32_t bunDark = g.color888(168, 108, 48);
    const uint32_t sausage = g.color888(190, 68, 46);
    const uint32_t shine = g.color888(232, 122, 92);
    const uint32_t mustard = g.color888(255, 214, 40);
    const uint32_t ink = g.color888(30, 16, 10);
    const uint32_t white = g.color888(255, 255, 255);
    const uint32_t shoe = g.color888(255, 79, 60); // ketchup-red sneakers

    // Wrapped at 2*pi seconds (a whole number of every cycle below) so the motion stays smooth after days of uptime
    const float t = (ms % 6283) / 1000.0f;
    const float stride = sinf(t * 7.0f);
    const int hop = excited ? (int)(fabsf(sinf(t * 6.0f)) * 12) : (int)(fabsf(cosf(t * 7.0f)) * 3);
    const int foot = ground - 3;
    const int hip = ground - 28 - hop;
    const int cy = hip - 40; // middle of the body

    // legs and shoes
    for (int side = -1; side <= 1; side += 2) {
        const int swing = (int)(stride * 11 * side);
        const int lift = (stride * side > 0) ? (int)(stride * side * 5) : 0;
        const int fx = x + side * 8 + swing;
        const int fy = foot - lift - hop;
        g.drawWideLine(x + side * 8, hip - 4, fx, fy, 2.5f, bunDark);
        g.fillRoundRect(fx - 5, fy - 2, 14, 6, 3, shoe);
    }

    // sausage, poking out above and below the bun
    g.fillRoundRect(x - 13, cy - 52, 26, 100, 13, sausage);
    g.fillRoundRect(x - 7, cy - 47, 5, 14, 2, shine);

    // the two halves of the bun
    g.fillRoundRect(x - 28, cy - 36, 22, 76, 11, bun);
    g.fillRoundRect(x + 6, cy - 36, 22, 76, 11, bun);
    g.drawRoundRect(x - 28, cy - 36, 22, 76, 11, bunDark);
    g.drawRoundRect(x + 6, cy - 36, 22, 76, 11, bunDark);

    // mustard zigzag below the face
    int px = x - 5, py = cy + 8;
    for (int i = 1; i <= 5; i++) {
        const int nx = x + ((i & 1) ? 6 : -6), ny = cy + 8 + i * 7;
        g.drawWideLine(px, py, nx, ny, 2.0f, mustard);
        px = nx;
        py = ny;
    }

    // face
    const bool blink = (ms % 3700) < 130;
    for (int side = -1; side <= 1; side += 2) {
        const int ex = x + side * 6, ey = cy - 20;
        if (blink) {
            g.drawFastHLine(ex - 4, ey, 9, ink);
        } else {
            g.fillCircle(ex, ey, 5, white);
            g.fillCircle(ex + 1, ey + 1, 2, ink);
        }
    }
    if (excited && ((ms / 220) & 1)) {
        g.fillCircle(x, cy - 5, 5, ink);
    } else {
        g.drawWideLine(x - 6, cy - 7, x, cy - 3, 1.2f, ink);
        g.drawWideLine(x, cy - 3, x + 6, cy - 7, 1.2f, ink);
    }

    // arms
    const int wave = excited ? (int)(sinf(t * 14.0f) * 7) : 0;
    const int swing = (int)(stride * 6);
    const int rx = x + 42, ry = excited ? cy - 30 + wave : cy + 16 - swing;
    const int lx = x - 42, ly = excited ? cy - 30 - wave : cy + 16 + swing;
    g.drawWideLine(x + 27, cy + 2, rx, ry, 2.5f, bunDark);
    g.drawWideLine(x - 27, cy + 2, lx, ly, 2.5f, bunDark);
    g.fillCircle(rx, ry, 5, white);
    g.fillCircle(lx, ly, 5, white);
}

} // namespace pagerui
#endif
