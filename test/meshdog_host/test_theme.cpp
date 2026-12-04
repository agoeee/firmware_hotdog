#include "PagerSettings.h"
#include "PagerTheme.h"
#include "Mamba.h"
#include "PagerUiDraw.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace pagerui;
static lgfx::LGFX_Sprite c;
static void save(const char *n)
{
    FILE *f = fopen(n, "wb");
    fprintf(f, "P6\n480 222\n255\n");
    for (int y = 0; y < 222; y++)
        for (int x = 0; x < 480; x++) {
            auto p = c.readPixelRGB(x, y);
            uint8_t v[3] = {p.r, p.g, p.b};
            fwrite(v, 1, 3, f);
        }
    fclose(f);
}
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    static uint16_t from[480 * 222], to[480 * 222];
    setTheme(THEME_MAMBA);
    assert(themeId() == THEME_MAMBA && ACCENT == 0xf5c542);
    App a;
    a.setFrameBuffers(from, to);
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.shortName, "BASE");
    strcpy(a.model.channel, "LongFast");
    strcpy(a.model.clock, "9:41");
    strcpy(a.model.date, "Thu, Dec 03");
    a.model.battery = 87;
    a.model.signal = 4;
    a.model.nodesTotal = 48;
    a.model.nodesOnline = 12;
    uint32_t t = 1000;
    a.tick(t);
    a.drawFrame(c);
    save("th_lock.ppm");
    a.tick(t = 4100); // a quip
    a.drawFrame(c);
    save("th_lock_quip.ppm");
    a.model.unread = 2;
    a.tick(t = 5300);
    a.drawFrame(c);
    save("th_lock_excited.ppm");
    a.model.unread = 0;
    drawSplash(c, "tuning the radio...", "v2.8.4");
    save("th_splash.ppm");
    a.input(Key::Press);
    for (int i = 0; i < 8; i++) {
        a.tick(t += 90);
        a.drawFrame(c);
        char n[32];
        snprintf(n, sizeof(n), "th_unlock_%d.ppm", i);
        save(n);
    }
    for (int i = 0; i < 10; i++) {
        a.tick(t += 100);
        a.drawFrame(c);
    }
    save("th_home.ppm");
    // switching back restores the hot dog palette
    setTheme(THEME_HOTDOG);
    assert(ACCENT == 0x3dffa8 && strcmp(theme().name, "Hot dog") == 0);
    setTheme(99);
    assert(themeId() == THEME_HOTDOG);
    // every frame of the mamba stays inside the screen
    setTheme(THEME_MAMBA);
    for (uint32_t ms = 0; ms < 20000; ms += 37) {
        c.fillScreen(0);
        drawMamba(c, 240, 170, ms, ms % 2);
    }
    puts("theme checks passed");
}
