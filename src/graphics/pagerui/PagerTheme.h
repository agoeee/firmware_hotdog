// Themes: the palette, the mascot and its lines.
#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{

using MascotFn = void (*)(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited);

struct Theme {
    const char *name;
    uint32_t bg, panel, line, accent, accentDim, text, dim, amber, red;
    uint32_t daySky, cloud; // the lock screen from 6 am to 6 pm
    MascotFn mascot;
    const char *const *quips;
    int quipCount;
    const char *excited; // a message waiting
    const char *cold;    // battery low
};

constexpr int THEME_COUNT = 3;
// THEME_WUBB is an Easter egg: type "wubb" on the lock screen; Settings lists it only while it is on
enum ThemeId : uint8_t { THEME_HOTDOG = 0, THEME_MAMBA = 1, THEME_WUBB = 2 };

const Theme &theme();
void setTheme(int id); // also sets the palette every screen draws with
int themeId();
const char *themeName(int id);

inline void drawMascot(lgfx::LGFXBase &g, int x, int ground, uint32_t ms, bool excited)
{
    theme().mascot(g, x, ground, ms, excited);
}

} // namespace pagerui
