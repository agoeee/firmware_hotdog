// Colours and text helpers shared by the MeshDog screens.
#pragma once
#include <LovyanGFX.hpp>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace pagerui
{

// The current theme's palette (PagerTheme.cpp)
extern uint32_t BG, PANEL, LINE, ACCENT, ACCENT_DIM, TEXT, DIM, AMBER, RED;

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

// Large text: lists, messages and settings in a bigger font with taller rows, for easier reading.
// Headers, hints, the status bar and the lock screen keep their size.
extern bool largeText;

// Whether needle appears in hay, ignoring case: the search boxes
inline bool containsNoCase(const char *hay, const char *needle)
{
    for (; *needle && *hay; hay++) {
        size_t i = 0;
        while (needle[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (!needle[i])
            return true;
    }
    return !*needle;
}

inline const lgfx::IFont *body()
{
    return largeText ? (const lgfx::IFont *)&fonts::FreeSans12pt7b : (const lgfx::IFont *)&fonts::Font2;
}
inline int rowH()
{
    return largeText ? 28 : 20;
} // list rows
inline int rows()
{
    return largeText ? 5 : 7;
} // list rows that fit between header and footer

// Shortens s in place, with "..", until it fits in w pixels of the font.
inline void fit(lgfx::LGFXBase &g, char *s, int w, const lgfx::IFont *font = &fonts::Font2)
{
    g.setFont(font);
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

// The highlight behind the selected row of a list: a panel band with an accent bar on the left.
inline void rowHighlight(lgfx::LGFXBase &g, int y, int h)
{
    g.fillRect(0, y - 1, 480, h, rgb(g, PANEL));
    g.fillRect(0, y - 1, 3, h, rgb(g, ACCENT));
}

// A scroll bar at the right edge for a list of total rows showing visible from top.
inline void scrollBar(lgfx::LGFXBase &g, int listY, int rowH, int visible, int total, int top)
{
    if (total <= visible)
        return;
    const int trackH = visible * rowH, barH = trackH * visible / total;
    g.fillRect(480 - 3, listY + (trackH - barH) * top / (total - visible), 2, barH, rgb(g, ACCENT_DIM));
}

// A steady colour per node, for its badge on lists and the map.
inline uint32_t badgeColor(uint32_t num)
{
    static const uint32_t colors[] = {0x3dffa8, 0x5ec8ff, 0xe6b955, 0xff8fb1, 0xb59dff, 0x8fe388, 0xff9f5e, 0x6fe0d6};
    return colors[(num * 2654435761U) >> 29];
}

// Deletes the last word of s, and any spaces after it (what holding Backspace does).
inline void deleteWord(char *s)
{
    size_t n = strlen(s);
    while (n && s[n - 1] == ' ')
        s[--n] = 0;
    while (n && s[n - 1] != ' ')
        s[--n] = 0;
}

// Drops the last UTF-8 character of s (what Backspace does)
inline void dropChar(char *s)
{
    size_t n = strlen(s);
    while (n && ((unsigned char)s[n - 1] & 0xC0) == 0x80)
        s[--n] = 0;
    if (n)
        s[n - 1] = 0;
}

// Scrolls a list so the selected row shows; with count, also so no blank rows show at the end.
template <typename T> inline void keepVisible(T &top, int index, int rows, int count = -1)
{
    if (index < top)
        top = (T)index;
    if (index >= top + rows)
        top = (T)(index - rows + 1);
    const int last = count > rows ? count - rows : 0;
    if (count >= 0 && top > last)
        top = (T)last;
}

// A short message in an amber pill that times out after three seconds.
struct Notice {
    char text[80] = "";
    uint32_t at = 0;
    bool on = false;
    void say(const char *msg, uint32_t now)
    {
        snprintf(text, sizeof(text), "%s", msg);
        at = now;
        on = true;
    }
    bool active(uint32_t now) const { return on && now - at < 3000; }
    // Draws it centred at y while it lasts (always, if hold); returns whether it showed.
    bool draw(lgfx::LGFXBase &g, uint32_t now, int y, bool hold = false)
    {
        if (!on || (!hold && now - at >= 3000)) {
            on = false;
            return false;
        }
        g.setFont(&fonts::Font2);
        const int w = g.textWidth(text) + 24;
        g.fillRoundRect(240 - w / 2, y, w, 20, 6, rgb(g, AMBER));
        pagerui::text(g, text, 240, y + 2, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
        return true;
    }
};

} // namespace pagerui
