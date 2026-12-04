#if defined(PAGER_UI)
#include "PagerTransitions.h"
#include "PagerTheme.h"
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include <math.h>
#include <string.h>

namespace pagerui
{
namespace
{

constexpr int W = WIDTH, H = HEIGHT;

uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
float hashf(uint32_t x)
{
    return (hash32(x) & 0xFFFF) / 65535.0f;
}
float clamp01(float v)
{
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
float seg(float p, float a, float b) // where p is between a and b, 0..1
{
    return clamp01((p - a) / (b - a));
}
float easeIn(float t)
{
    return t * t;
}
float easeOutCubic(float t)
{
    const float u = 1 - t;
    return 1 - u * u * u;
}
float easeInOut(float t)
{
    return t < 0.5f ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t);
}

// The sprite keeps RGB565 with its bytes swapped.
uint16_t raw(uint32_t hex)
{
    const uint16_t c = (uint16_t)(((hex >> 8) & 0xF800) | ((hex >> 5) & 0x07E0) | ((hex >> 3) & 0x001F));
    return (uint16_t)((c >> 8) | (c << 8));
}

struct Palette {
    uint16_t bg, panel, dim, accentDim, accent, white, mustard;
    Palette()
        : bg(raw(BG)), panel(raw(PANEL)), dim(raw(DIM)), accentDim(raw(ACCENT_DIM)), accent(raw(ACCENT)), white(raw(0xffffff)),
          mustard(raw(theme().edge))
    {
    }
};

void fillRow(uint16_t *row, uint16_t v, int x0 = 0, int n = W)
{
    for (int x = x0; x < x0 + n && x < W; x++)
        row[x] = v;
}

// Copies a row shifted sideways by off, wrapping round.
void copyRowWrap(uint16_t *dst, const uint16_t *src, int off)
{
    off %= W;
    if (off < 0)
        off += W;
    if (!off) {
        memcpy(dst, src, W * 2);
        return;
    }
    memcpy(dst + off, src, (W - off) * 2);
    memcpy(dst, src + W - off, off * 2);
}

float easeInOutCubic(float t)
{
    return t < 0.5f ? 4 * t * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) * (-2 * t + 2) / 2;
}

// Copies the part of row src that lands in [x0, x1) when src is drawn shifted right by off.
void copyShifted(uint16_t *dst, const uint16_t *src, int off, int x0, int x1)
{
    int a = x0 > off ? x0 : off, b = x1 < off + W ? x1 : off + W;
    if (a < 0)
        a = 0;
    if (b > W)
        b = W;
    if (b > a)
        memcpy(dst + a, src + (a - off), (size_t)(b - a) * 2);
}

// A push: the new screen slides over the old one, which drifts the same way at a third of the
// speed. Going back, the current screen slides off and uncovers the one below.
void slide(lgfx::LGFX_Sprite &g, uint16_t *out, const uint16_t *A, const uint16_t *B, float p, bool back)
{
    const float e = easeInOutCubic(p);
    int edge; // where the sliding screen begins
    if (!back) {
        edge = (int)lroundf(W * (1 - e));
        const int under = (int)lroundf(-W * 0.3f * e);
        for (int y = 0; y < H; y++) {
            copyShifted(out + y * W, A + y * W, under, 0, edge);
            copyShifted(out + y * W, B + y * W, edge, edge, W);
        }
    } else {
        edge = (int)lroundf(W * e);
        const int under = (int)lroundf(-W * 0.3f * (1 - e));
        for (int y = 0; y < H; y++) {
            copyShifted(out + y * W, B + y * W, under, 0, edge);
            copyShifted(out + y * W, A + y * W, edge, edge, W);
        }
    }
    // A soft shadow on the screen underneath, and a hairline on the sliding edge
    static const uint32_t shade[] = {0x020403, 0x030605, 0x040806};
    for (int i = 0; i < 3; i++)
        if (edge - 1 - i >= 0 && edge - 1 - i < W)
            g.drawFastVLine(edge - 1 - i, 0, H, rgb(g, shade[i]));
    if (edge > 0 && edge < W)
        g.drawFastVLine(edge, 0, H, rgb(g, ACCENT_DIM));
}

// The torn edge behind the running mascot: a zigzag, or a smooth wave for the snake.
int zig(int y)
{
    if (theme().wavyEdge)
        return (int)lroundf(sinf(y * 0.11f) * 6);
    const int k = (y / 6) & 1, f = y % 6;
    return k ? f * 2 - 6 : 6 - f * 2;
}

void hotdogRun(lgfx::LGFX_Sprite &g, uint16_t *out, const uint16_t *A, const uint16_t *B, float p, uint32_t ms, uint32_t frame,
               const Palette &c)
{
    const float dash = 0.3f; // first it dashes off to the right from its spot on the lock screen
    if (p < dash) {
        memcpy(out, A, (size_t)W * H * 2);
        const float u = easeIn(seg(p, 0, dash));
        const int x = (int)(MASCOT_X + (W - MASCOT_X + 60) * u);
        for (int i = 0; i < 4 && u > 0.1f; i++)
            g.drawFastHLine(x - 40 - i * 14, MASCOT_GROUND - 70 + i * 16, 20 + i * 6, rgb(g, ACCENT_DIM));
        drawMascot(g, x, MASCOT_GROUND, ms * 3, false);
        return;
    }
    // then sprints back in from the left, dragging the new screen behind it
    const int ground = H - 12;
    const float u = seg(p, dash + 0.04f, 0.97f);
    const int x = (int)(-60 + (W + 160) * easeInOut(u)); // the middle of the hot dog
    const int edge = x - 34;
    for (int y = 0; y < H; y++) {
        uint16_t *row = out + y * W;
        int e = edge + zig(y);
        e = e < 0 ? 0 : e > W ? W : e;
        if (e > 0)
            memcpy(row, B + y * W, e * 2);
        if (e < W)
            memcpy(row + e, A + y * W + e, (W - e) * 2);
        if (e > 3 && e < W) // a stripe of mustard along the tear
            fillRow(row, c.mustard, e - 3, 3);
    }
    if (edge < W) // speed lines
        for (int i = 0; i < 7; i++) {
            const int sy = 30 + i * 26;
            const int len = 24 + (int)(hashf(i * 13) * 60);
            g.drawFastHLine(edge - len - 16, sy, len, rgb(g, ACCENT_DIM));
        }
    if (u > 0.05f && u < 0.8f) // puffs off its heels
        for (int i = 0; i < 5; i++) {
            const float age = fmodf(i * 0.2f + ms / 450.0f, 1.0f); // a steady trail of puffs
            g.fillCircle(x - 18 - (int)(age * 50), ground - 2 - (int)(age * 14), 2 + (int)(age * 3), rgb(g, DIM));
        }
    if (x > -50 && x < W + 50)
        drawMascot(g, x, ground, ms * 3, false); // three times the pace of its stroll
}

void groundPound(lgfx::LGFX_Sprite &g, uint16_t *out, const uint16_t *A, const uint16_t *B, float p, uint32_t ms, uint32_t frame,
                 const Palette &c)
{
    const int ground = MASCOT_GROUND, cx = MASCOT_X;
    const float hit = 0.28f;
    const float r = p < hit ? 0 : 340 * easeOutCubic(seg(p, hit, 0.86f)); // the shockwave
    int shx = 0, shy = 0;
    if (p >= hit) { // a hard shake on landing that dies away
        const float sk = 3 * (1 - seg(p, hit, hit + 0.2f));
        shx = (int)(sk * (hashf(frame * 3) - 0.5f) * 2);
        shy = (int)(sk * (hashf(frame * 5 + 1) - 0.5f) * 2);
    }
    for (int y = 0; y < H; y++) {
        uint16_t *row = out + y * W;
        int sy = y - shy;
        sy = sy < 0 ? 0 : sy >= H ? H - 1 : sy;
        const float dy = (float)(sy - ground);
        const float span = r * r - dy * dy;
        if (span <= 0) {
            copyRowWrap(row, A + sy * W, shx);
            continue;
        }
        const int half = (int)sqrtf(span);
        copyRowWrap(row, A + sy * W, shx);
        int a = cx - half + shx, b = cx + half + shx;
        a = a < 0 ? 0 : a;
        b = b > W ? W : b;
        for (int xx = a; xx < b; xx++) {
            int sx = xx - shx;
            sx = sx < 0 ? 0 : sx >= W ? W - 1 : sx;
            row[xx] = B[sy * W + sx];
        }
    }
    if (r > 2)
        for (int k = 0; k < 3; k++)
            g.drawCircle(cx + shx, ground + shy, (int)r - k, k == 1 ? rgb(g, 0xffffff) : rgb(g, ACCENT));
    // It falls feet first, squashes on landing, and stays: the lock screen takes over from here
    int gy = ground;
    if (p < hit)
        gy = (int)(-20 + (ground + 20) * easeIn(seg(p, 0, hit)));
    const bool landing = p >= hit && p < hit + 0.1f;
    if (landing) // dust thrown out both ways
        for (int i = 0; i < 12; i++) {
            const float d = seg(p, hit, hit + 0.1f) * (30 + hashf(i) * 70);
            const int dir = i & 1 ? 1 : -1;
            g.fillCircle(cx + shx + dir * (int)(20 + d), ground - 3 - (int)(hashf(i + 9) * 12), 3, rgb(g, DIM));
        }
    drawMascot(g, cx + shx, gy + shy + (landing ? 4 : 0), ms, landing);
}

} // namespace

uint32_t transitionMs(Trans t)
{
    switch (t) {
    case Trans::Forward:
    case Trans::Back:
        return 300;
    case Trans::Unlock:
        return 700;
    case Trans::Lock:
        return 650;
    default:
        return 0;
    }
}

void composeTransition(Trans t, lgfx::LGFX_Sprite &g, const uint16_t *from, const uint16_t *to, float p, uint32_t elapsed,
                       uint32_t frame)
{
    uint16_t *out = (uint16_t *)g.getBuffer();
    if (!out)
        return;
    const Palette c; // the theme can change between transitions
    switch (t) {
    case Trans::Forward:
        slide(g, out, from, to, p, false);
        break;
    case Trans::Back:
        slide(g, out, from, to, p, true);
        break;
    case Trans::Unlock:
        hotdogRun(g, out, from, to, p, elapsed, frame, c);
        break;
    case Trans::Lock:
        groundPound(g, out, from, to, p, elapsed, frame, c);
        break;
    default:
        break;
    }
}

} // namespace pagerui
#endif
