#if defined(PAGER_UI)
#include "PagerTheme.h"
#include "Hotdog.h"
#include "Mamba.h"
#include "PagerUiDraw.h"

namespace pagerui
{

// The palette every screen draws with: the hot dog's until setTheme() picks another
uint32_t BG = 0x060a09, PANEL = 0x0b120e, LINE = 0x16241c, ACCENT = 0x3dffa8, ACCENT_DIM = 0x1f6f4e, TEXT = 0xb9d4c6,
         DIM = 0x5f8074, AMBER = 0xe6b955, RED = 0xff6b5e;

namespace
{
const char *const HOTDOG_QUIPS[] = {"relish the signal", "i'm on a roll", "mustard the courage", "frankly, all clear",
                                    "ketchup with me later"};
const char *const MAMBA_QUIPS[] = {"sssignal looking smooth", "stay low, stay cool", "no venom, just vibes",
                                   "hiss-teria on the mesh", "slide into my DMs"};

const Theme THEMES[THEME_COUNT] = {
    {"Hot dog", 0x060a09, 0x0b120e, 0x16241c, 0x3dffa8, 0x1f6f4e, 0xb9d4c6, 0x5f8074, 0xe6b955, 0xff6b5e, 0xffd628, false,
     drawHotdog, HOTDOG_QUIPS, 5, "hot off the mesh!", "i'm running cold..."},
    // Night-club black and purple with gold, for a snake in shades
    {"Black mamba", 0x07050b, 0x120d1a, 0x241a31, 0xf5c542, 0x7d6322, 0xe2d8ec, 0x86779a, 0xff6fb5, 0xff5a5a, 0xf5c542, true,
     drawMamba, MAMBA_QUIPS, 5, "ssssomething new!", "feeling cold-blooded..."},
};
int current = THEME_HOTDOG;
} // namespace

void setTheme(int id)
{
    if (id < 0 || id >= THEME_COUNT)
        id = THEME_HOTDOG;
    current = id;
    const Theme &t = THEMES[id];
    BG = t.bg;
    PANEL = t.panel;
    LINE = t.line;
    ACCENT = t.accent;
    ACCENT_DIM = t.accentDim;
    TEXT = t.text;
    DIM = t.dim;
    AMBER = t.amber;
    RED = t.red;
}

const Theme &theme()
{
    return THEMES[current];
}

int themeId()
{
    return current;
}

const char *themeName(int id)
{
    return id >= 0 && id < THEME_COUNT ? THEMES[id].name : "?";
}

} // namespace pagerui
#endif
