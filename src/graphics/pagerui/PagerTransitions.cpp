#if defined(PAGER_UI)
#include "PagerTransitions.h"
#include "Hotdog.h"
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
float easeOutBack(float t, float s)
{
    const float u = t - 1;
    return 1 + (s + 1) * u * u * u + s * u * u;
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
          mustard(raw(0xffd628))
    {
    }
};

void noiseRow(uint16_t *row, uint32_t seed, const Palette &c)
{
    const uint16_t shades[4] = {c.bg, c.accentDim, c.dim, c.accent};
    for (int x = 0; x < W; x += 2) {
        const uint32_t h = hash32(seed + x * 2654435761U);
        const uint16_t v = shades[(h >> 7) & 3 & ((h >> 3) & 1 ? 3 : 1)];
        row[x] = v;
        row[x + 1] = v;
    }
}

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

void channel(uint16_t *out, const uint16_t *A, const uint16_t *B, float p, uint32_t ms, uint32_t frame, bool rewind,
             const Palette &c)
{
    const float t = ms / 1000.0f;
    const uint16_t *src;
    float amp, stat, roll;
    if (p < 0.34f) { // the old picture loses hold
        const float u = seg(p, 0, 0.34f);
        src = A;
        amp = 38 * easeIn(u);
        stat = 0.45f * seg(p, 0.1f, 0.34f);
        roll = rewind ? -0.55f * H * easeIn(u) : 0;
    } else if (p < 0.48f) { // nothing but static
        src = nullptr;
        amp = stat = roll = 0;
    } else { // the new one rolls in and locks
        const float u = seg(p, 0.48f, 1), e = 1 - easeOutCubic(u);
        src = B;
        amp = 38 * e;
        stat = 0.45f * (1 - seg(p, 0.48f, 0.78f));
        roll = rewind ? 0.55f * H * (1 - easeOutBack(u, 1.4f)) : 0;
    }
    const int iroll = (int)roll;
    for (int y = 0; y < H; y++) {
        uint16_t *row = out + y * W;
        const uint32_t rs = hash32(y * 131 + frame * 7919);
        if (!src || (rs & 0xFFFF) < stat * 65535) {
            noiseRow(row, rs, c);
            continue;
        }
        int sy = (y + iroll) % H;
        if (sy < 0)
            sy += H;
        const float wob =
            rewind ? 0.22f * sinf(y * 0.21f + t * 60) : 0.6f * sinf(y * 0.045f + t * 20) + 0.4f * sinf(y * 0.13f - t * 31);
        const int off = (int)(amp * wob) + (int)(((int)((rs >> 16) % 9) - 4) * amp / 20);
        copyRowWrap(row, src + sy * W, off);
    }
    if (rewind && src) // tracking bands racing up the picture
        for (int b = 0; b < 3; b++) {
            const int by = H - (int)fmodf(t * 1100 + b * 97, H + 30);
            for (int y = by; y < by + 5 + b * 3; y++)
                if (y >= 0 && y < H)
                    noiseRow(out + y * W, hash32(y * 17 + frame * 31 + b), c);
            if (by - 1 >= 0 && by - 1 < H)
                fillRow(out + (by - 1) * W, c.white);
        }
    if (!src) { // a bright bar rolls through the static
        const int by = (int)fmodf(t * 1700, H);
        fillRow(out + by * W, c.white);
        fillRow(out + ((by + 1) % H) * W, c.accent);
        fillRow(out + ((by + 2) % H) * W, c.accentDim);
    }
}

// The torn edge behind the running hot dog: a mustard zigzag.
int zig(int y)
{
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
            g.drawFastHLine(x - 40 - i * 14 - (int)(hashf(frame + i) * 10), MASCOT_GROUND - 70 + i * 16, 20 + i * 6,
                            rgb(g, ACCENT_DIM));
        drawHotdog(g, x, MASCOT_GROUND, ms * 3, false);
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
            const int sy = 24 + i * 27 + (int)(hashf(i + frame / 2) * 8);
            const int len = 24 + (int)(hashf(i * 13) * 60);
            g.drawFastHLine(edge - len - 16, sy, len, rgb(g, ACCENT_DIM));
        }
    if (u > 0.05f && u < 0.8f) // puffs off its heels
        for (int i = 0; i < 5; i++) {
            const float age = hashf(frame * 5 + i);
            g.fillCircle(x - 18 - (int)(age * 50), ground - 2 - (int)(age * 14), 2 + (int)(age * 3), rgb(g, DIM));
        }
    if (x > -50 && x < W + 50)
        drawHotdog(g, x, ground, ms * 3, false); // three times the pace of its stroll
}

void groundPound(lgfx::LGFX_Sprite &g, uint16_t *out, const uint16_t *A, const uint16_t *B, float p, uint32_t ms, uint32_t frame,
                 const Palette &c)
{
    const int ground = MASCOT_GROUND, cx = MASCOT_X;
    const float hit = 0.28f;
    const float r = p < hit ? 0 : 340 * easeOutCubic(seg(p, hit, 0.86f)); // the shockwave
    int shx = 0, shy = 0;
    if (p >= hit) { // a hard shake on landing that dies away
        const float sk = 8 * (1 - seg(p, hit, hit + 0.3f));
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
    drawHotdog(g, cx + shx, gy + shy + (landing ? 4 : 0), ms, landing);
}

} // namespace

uint32_t transitionMs(Trans t)
{
    switch (t) {
    case Trans::Forward:
        return 380;
    case Trans::Back:
        return 400;
    case Trans::Unlock:
        return 720;
    case Trans::Lock:
        return 760;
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
    static const Palette c;
    switch (t) {
    case Trans::Forward:
        channel(out, from, to, p, elapsed, frame, false, c);
        break;
    case Trans::Back:
        channel(out, from, to, p, elapsed, frame, true, c);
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
