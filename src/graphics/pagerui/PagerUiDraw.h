// Colours and text helpers shared by the MeshDog screens.
#pragma once
#include <LovyanGFX.hpp>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace pagerui
{

constexpr uint32_t BG = 0x060a09, PANEL = 0x0b120e, LINE = 0x16241c, ACCENT = 0x3dffa8;
constexpr uint32_t ACCENT_DIM = 0x1f6f4e, TEXT = 0xb9d4c6, DIM = 0x5f8074, AMBER = 0xe6b955, RED = 0xff6b5e;

inline uint32_t rgb(lgfx::LGFXBase &g, uint32_t hex)
{
    return g.color888((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF);
}

// The built-in fonts are ASCII only: each other character shows as '?' until the emoji step.
inline void ascii(const char *s, char *out, size_t size)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && n + 1 < size; p++) {
        if (*p < 0x80)
            out[n++] = *p < 0x20 ? ' ' : (char)*p;
        else if (*p >= 0xC0) // first byte of a character; the rest are skipped
            out[n++] = '?';
    }
    out[n] = 0;
}

inline void text(lgfx::LGFXBase &g, const char *s, int x, int y, uint32_t color, const lgfx::IFont *font = &fonts::Font2,
                 lgfx::textdatum_t datum = lgfx::textdatum_t::top_left)
{
    g.setFont(font);
    g.setTextDatum(datum);
    g.setTextColor(rgb(g, color));
    char clean[240];
    ascii(s, clean, sizeof(clean));
    g.drawString(clean, x, y);
}

// Shortens s in place, with "..", until it fits in w pixels of Font2.
inline void fit(lgfx::LGFXBase &g, char *s, int w)
{
    g.setFont(&fonts::Font2);
    size_t len = strlen(s);
    if (g.textWidth(s) <= w)
        return;
    while (len > 2) {
        s[--len] = 0;
        s[len - 1] = '.';
        s[len - 2] = '.';
        if (g.textWidth(s) <= w)
            return;
    }
}

} // namespace pagerui
