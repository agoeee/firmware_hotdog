#if defined(PAGER_UI)
#include "Mamba.h"
#include <math.h>

namespace pagerui
{

void drawMamba(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited)
{
    x -= 16;                                      // her head leans right, so centre the whole of her on x
    const uint32_t body = g.color888(43, 42, 51); // charcoal scales
    const uint32_t back = g.color888(64, 62, 76); // light along the spine
    const uint32_t belly = g.color888(96, 92, 108);
    const uint32_t ink = g.color888(14, 12, 18);
    const uint32_t gold = g.color888(245, 197, 66);
    const uint32_t lens = g.color888(18, 14, 26);
    const uint32_t white = g.color888(255, 255, 255);
    const uint32_t tongue = g.color888(255, 70, 110);
    const uint32_t hair = g.color888(38, 26, 20);
    const uint32_t hairLit = g.color888(88, 62, 44);
    const uint32_t rim = g.color888(122, 98, 150); // a soft outline so she reads on a dark screen

    const float t = (ms % 6283) / 1000.0f; // a whole number of every cycle below, so no jump after days
    const float phase = t * 6.0f;
    const int rise = excited ? 62 + (int)(fabsf(sinf(t * 6.0f)) * 6) : 54 + (int)(sinf(t * 2.0f) * 2);

    // Her body as a tube of circles: along the ground with a travelling hump, then up the neck
    constexpr int STEPS = 64;
    int px[STEPS + 1], py[STEPS + 1], pr[STEPS + 1];
    for (int i = 0; i <= STEPS; i++) {
        const float s = (float)i / STEPS;
        const float r = s < 0.6f ? 2.5f + 6.5f * (s / 0.6f) : 9.0f - 1.5f * ((s - 0.6f) / 0.4f);
        float fx, fy;
        if (s < 0.6f) {
            const float hump = fmaxf(0.0f, sinf(s * 15.0f - phase)) * 7.0f * (s / 0.6f + 0.3f);
            fx = x - 64 + (s / 0.6f) * 70;
            fy = ground - r - hump;
        } else {
            const float u = (s - 0.6f) / 0.4f, e = u * u * (3 - 2 * u);
            fx = x + 6 - sinf(u * 3.1416f) * 11 + u * 10 + sinf(t * 2.0f) * 2 * u;
            fy = ground - r - e * rise;
        }
        px[i] = (int)lroundf(fx);
        py[i] = (int)lroundf(fy);
        pr[i] = (int)lroundf(r);
    }
    for (int i = 0; i <= STEPS; i++)
        g.fillCircle(px[i], py[i], pr[i] + 1, rim);
    for (int i = 0; i <= STEPS; i++)
        g.fillCircle(px[i], py[i], pr[i], body);
    for (int i = 4; i <= STEPS; i++) { // belly along the underside, spine light along the top
        const bool neck = i > STEPS * 6 / 10;
        g.fillCircle(px[i] + (neck ? pr[i] / 2 : 0), py[i] + (neck ? 0 : pr[i] / 2), pr[i] / 2, belly);
        g.drawPixel(px[i] - (neck ? pr[i] / 2 : 0), py[i] - (neck ? 0 : pr[i] - 1), back);
    }

    // Head, snout to the right
    const int hx = px[STEPS] + 6, hy = py[STEPS] - 6;
    g.fillEllipse(hx + 10, hy, 22, 13, rim);
    g.fillEllipse(hx + 10, hy, 21, 12, body);

    // Forked tongue: a flick every couple of seconds, out to stay when excited
    const uint32_t flick = ms % 1900;
    if (excited || flick < 320) {
        const int reach = excited ? 12 : (int)(sinf(flick / 320.0f * 3.1416f) * 12);
        const int tx = hx + 31, ty = hy + 6;
        if (reach > 1) {
            g.drawLine(tx, ty, tx + reach, ty, tongue);
            g.drawLine(tx + reach, ty, tx + reach + 3, ty - 3, tongue);
            g.drawLine(tx + reach, ty, tx + reach + 3, ty + 3, tongue);
        }
    }

    // Afro behind and above the head, a little bounce when excited, with a gold pick in it
    const int bounce = excited ? (int)(sinf(t * 12.0f) * 2) : 0;
    const int ax = hx - 6, ay = hy - 15 + bounce;
    for (int pass = 0; pass < 2; pass++) { // outline, then fill
        const uint32_t c = pass ? hair : rim;
        const int grow = pass ? 0 : 1;
        g.fillCircle(ax, ay, 15 + grow, c);
        for (int k = 0; k < 10; k++) {
            const float a = k * 0.628f;
            g.fillCircle(ax + (int)(cosf(a) * 14), ay + (int)(sinf(a) * 12), 7 + grow, c);
        }
    }
    static const int8_t curls[][2] = {{-8, -9}, {3, -13}, {11, -6}, {-14, 0}, {-4, 2}, {8, 4}, {-1, -5}};
    for (const auto &q : curls)
        g.drawCircle(ax + q[0], ay + q[1], 2, hairLit);
    g.fillRect(ax + 12, ay - 26, 3, 11, gold); // the pick
    for (int k = 0; k < 3; k++)
        g.drawFastVLine(ax + 11 + k * 2, ay - 15, 6, gold);
    g.fillEllipse(hx + 12, hy + 1, 19, 11, body); // the face sits in front of the hair

    // Round shades with a glint that slides across now and then
    const int gy = hy - 4;
    for (int k = 0; k < 2; k++) {
        const int gx = hx + 10 + k * 12;
        g.fillCircle(gx, gy, 6, gold);
        g.fillCircle(gx, gy, 4, lens);
        const uint32_t glint = ms % 4200;
        const int sx = glint < 500 ? -3 + (int)(glint / 500.0f * 6) : -2;
        g.drawPixel(gx + sx, gy - 2, white);
        g.drawPixel(gx + sx + 1, gy - 1, white);
    }
    g.drawFastHLine(hx + 16, gy - 1, 2, gold);        // bridge
    g.drawLine(hx + 4, gy - 1, hx - 4, gy - 4, gold); // arm back into the afro
    g.fillEllipse(hx + 15, hy + 7, 14, 4, belly);     // pale jaw below the shades
    g.drawFastHLine(hx + 17, hy + 7, 13, ink);        // a grin
    g.drawPixel(hx + 16, hy + 6, ink);
    g.drawPixel(hx + 29, hy + 6, ink);
    g.drawPixel(hx + 29, hy - 3, ink); // nostril
}

} // namespace pagerui
#endif
