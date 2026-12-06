#if defined(PAGER_UI)
#include "Wubb.h"
#include <math.h>

namespace pagerui
{

void drawWubb(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited)
{
    const uint32_t skin = g.color888(120, 74, 48);
    const uint32_t skinLit = g.color888(150, 96, 64);
    const uint32_t tee = g.color888(214, 214, 210);
    const uint32_t teeShade = g.color888(170, 170, 166);
    const uint32_t shorts = g.color888(36, 150, 84);
    const uint32_t shortsLit = g.color888(70, 186, 116);
    const uint32_t sock = g.color888(28, 28, 30);
    const uint32_t shoe = g.color888(246, 246, 246);
    const uint32_t shoeRed = g.color888(226, 52, 52);
    const uint32_t cap = g.color888(78, 120, 112);
    const uint32_t ink = g.color888(20, 12, 8);
    const uint32_t white = g.color888(255, 255, 255);
    const uint32_t gold = g.color888(240, 196, 64);
    const uint32_t wubb = g.color888(255, 112, 52);
    const uint32_t wubbTip = g.color888(232, 74, 30);
    const uint32_t clip = g.color888(120, 120, 128);
    const uint32_t rim = g.color888(90, 110, 96); // soft outline so he reads on a dark screen

    // Wrapped at 2*pi seconds (a whole number of every cycle below) so the motion stays smooth after days of uptime
    const float t = (ms % 6283) / 1000.0f;
    const float beat = sinf(t * (excited ? 12.0f : 6.0f)); // the McDonald's: knees in, knees out, on the beat
    const int bob = (int)(fabsf(beat) * (excited ? 6 : 3));
    const int spread = 24 + (int)(beat * 8);

    const int hipY = ground - 50 + bob;
    const int kneeY = ground - 30 + bob / 2;
    const int shoulderY = hipY - 34;

    // Sneakers and shins
    for (int side = -1; side <= 1; side += 2) {
        const int fx = x + side * 26, fy = ground - 3;
        const int kx = x + side * spread;
        g.drawWideLine(fx, fy - 6, kx, kneeY, 3.5f, skin);
        g.drawWideLine(fx, fy - 6, fx + (kx - fx) / 4, fy - 12, 3.5f, sock);
        g.fillRoundRect(fx - 9 + side * 2, fy - 5, 18, 8, 4, shoe);
        g.drawFastHLine(fx - 5 + side * 2, fy - 2, 9, shoeRed);
    }

    // Thighs in bike shorts, from the hips out to just above the knees
    for (int side = -1; side <= 1; side += 2) {
        const int kx = x + side * spread;
        g.drawWideLine(x + side * 10, hipY, kx, kneeY, 7.5f, rim);
        g.drawWideLine(x + side * 10, hipY, kx, kneeY, 6.5f, shorts);
        g.drawWideLine(x + side * 10, hipY - 3, x + side * (spread - 4), kneeY - 4, 1.2f, shortsLit);
        g.fillCircle(kx, kneeY, 5, skin); // knee cap below the hem
    }
    g.fillRoundRect(x - 17, hipY - 8, 34, 14, 6, shorts); // seat

    // Tee, leaning forward over the knees
    g.fillRoundRect(x - 20, shoulderY - 2, 40, hipY - shoulderY, 10, rim);
    g.fillRoundRect(x - 19, shoulderY - 1, 38, hipY - shoulderY - 2, 9, tee);
    g.drawFastVLine(x - 9, shoulderY + 8, hipY - shoulderY - 14, teeShade);

    // Arms: hands planted on the knees
    for (int side = -1; side <= 1; side += 2) {
        const int sx = x + side * 17, sy = shoulderY + 4;
        const int kx = x + side * spread, ky = kneeY - 3;
        g.fillRoundRect(sx - 5, sy - 3, 10, 9, 3, tee); // sleeve
        g.drawWideLine(sx, sy + 4, kx, ky, 3.0f, skin);
        g.fillCircle(kx, ky, 4, skinLit);
        if (side < 0)
            g.drawWideLine(sx + (kx - sx) * 3 / 4 - 2, sy + 4 + (ky - sy - 4) * 3 / 4, sx + (kx - sx) * 3 / 4 + 2,
                           sy + 4 + (ky - sy - 4) * 3 / 4, 2.0f, gold); // wristband
    }

    // The wubb, clipped to his waistband at the right hip, swinging out to the side on the beat (in front of the arm)
    {
        const int cx = x + 20, cy = hipY - 6;
        const float swing = excited ? 0.8f + sinf(t * 12.0f) * 0.45f : 0.75f + beat * 0.25f; // radians out from straight down
        const int len = 22;
        const int ex = cx + (int)(sinf(swing) * len), ey = cy + (int)(cosf(swing) * len);
        g.drawWideLine(cx, cy, ex, ey, 4.0f, wubb);
        g.fillCircle(ex, ey, 5, wubbTip);
        g.fillRect(cx - 3, cy - 3, 6, 5, clip);
    }

    // Head, tipped forward, with a patterned cap
    const int hx = x + 3, hy = shoulderY - 12;
    g.fillCircle(hx, hy, 12, skin);
    g.fillEllipse(hx, hy - 6, 13, 8, cap);
    g.fillRect(hx - 13, hy - 4, 26, 3, cap);
    g.fillRoundRect(hx + 6, hy - 4, 12, 4, 2, cap); // brim
    static const int8_t dots[][2] = {{-8, -8}, {-3, -11}, {3, -9}, {8, -7}, {-5, -5}, {1, -6}, {6, -11}};
    static const uint32_t dotRgb[] = {0xe24a4a, 0x4a8be2, 0xf0c440, 0xe24a4a, 0xf0c440, 0x4a8be2, 0xffffff};
    for (int i = 0; i < 7; i++)
        g.fillCircle(hx + dots[i][0], hy + dots[i][1], 1, g.color888(dotRgb[i] >> 16, (dotRgb[i] >> 8) & 0xff, dotRgb[i] & 0xff));

    // Face: we love to see you smile
    const bool blink = (ms % 3400) < 120;
    for (int side = -1; side <= 1; side += 2) {
        const int ex = hx + 2 + side * 5, ey = hy + 1;
        if (blink)
            g.drawFastHLine(ex - 2, ey, 5, ink);
        else {
            g.fillCircle(ex, ey, 2, white);
            g.drawPixel(ex + 1, ey, ink);
        }
    }
    if (excited && ((ms / 200) & 1)) {
        g.fillEllipse(hx + 2, hy + 7, 4, 3, ink);
    } else {
        g.drawWideLine(hx - 3, hy + 6, hx + 2, hy + 9, 1.0f, ink);
        g.drawWideLine(hx + 2, hy + 9, hx + 7, hy + 6, 1.0f, ink);
    }
}

} // namespace pagerui
#endif
