#if defined(PAGER_UI)
#include "PagerTheme.h"
#include "Hotdog.h"
#include "Mamba.h"
#include "Wubb.h"
#include "PagerUiDraw.h"

namespace pagerui
{

// The palette every screen draws with: the hot dog's until setTheme() picks another
bool largeText = false;
uint32_t BG = 0x0e0906, PANEL = 0x1b120b, LINE = 0x3a2617, ACCENT = 0xffc53d, ACCENT_DIM = 0x86621c, TEXT = 0xf6e6cc,
         DIM = 0xa58a6c, AMBER = 0x9fe15a, RED = 0xff4f3c;

namespace
{
const char *const HOTDOG_QUIPS[] = {"relish the signal", "i'm on a roll", "mustard the courage", "frankly, all clear",
                                    "ketchup with me later"};
const char *const MAMBA_QUIPS[] = {"sssignal looking smooth", "stay low, stay cool", "no venom, just vibes",
                                   "hiss-teria on the mesh", "slide into my DMs"};
const char *const WUBB_QUIPS[] = {"doing the McDonald's", "we love to see you smile", "wubb wubb wubb",
                                  "knees in, knees out", "the mesh got me dancing"};

const Theme THEMES[THEME_COUNT] = {
    // A grill at night: charcoal brown, bun-cream text, mustard, relish green and ketchup red
    {"Hot dog", 0x0e0906, 0x1b120b, 0x3a2617, 0xffc53d, 0x86621c, 0xf6e6cc, 0xa58a6c, 0x9fe15a, 0xff4f3c, 0x4f86c6, 0xf2f4f7,
     drawHotdog, HOTDOG_QUIPS, 5, "hot off the mesh!", "i'm running cold..."},
    // Night-club black and purple with gold, for a snake in shades
    {"Black mamba", 0x07050b, 0x120d1a, 0x241a31, 0xf5c542, 0x7d6322, 0xe2d8ec, 0x86779a, 0xff6fb5, 0xff5a5a, 0x4b3d7a, 0xd9cfe8,
     drawMamba, MAMBA_QUIPS, 5, "ssssomething new!", "feeling cold-blooded..."},
    // Block-party night: black, his green shorts, the wubb's orange
    {"Wubb", 0x07100a, 0x0f1d13, 0x1f3a27, 0xff7a3d, 0x8a4422, 0xeef3ee, 0x8fa597, 0x5fd38a, 0xff4f4f, 0x5aa7d8, 0xf2f4f7,
     drawWubb, WUBB_QUIPS, 5, "new message, time to wubb!", "running low on wubb..."},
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
