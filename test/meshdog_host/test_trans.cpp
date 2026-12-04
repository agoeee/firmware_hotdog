#include "PagerSettings.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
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
static uint32_t now = 1000;
static void film(App &a, const char *name, int frames, uint32_t total)
{
    for (int i = 0; i < frames; i++) {
        a.tick(now);
        a.drawFrame(c);
        char p[64];
        snprintf(p, sizeof(p), "t_%s_%d.ppm", name, i);
        save(p);
        now += total / (frames - 1);
    }
    for (int i = 0; i < 20; i++) { // let it finish
        now += 40;
        a.tick(now);
        a.drawFrame(c);
    }
    assert(!a.transitioning());
}
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    static uint16_t from[480 * 222], to[480 * 222];
    App a;
    a.setFrameBuffers(from, to);
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.shortName, "BASE");
    strcpy(a.model.channel, "LongFast");
    strcpy(a.model.clock, "9:41");
    a.model.battery = 87;
    a.model.nodesTotal = 48;
    a.model.nodesOnline = 12;
    a.tick(now);
    a.drawFrame(c);
    a.input(Key::Press);
    assert(a.transitioning());
    film(a, "unlock", 8, 700);
    a.input(Key::Press);
    film(a, "forward", 6, 300);
    a.input(Key::Back);
    film(a, "back", 6, 300);
    a.input(Key::Back);
    film(a, "lock", 6, 650);
    // a lock during a transition, and sleep, must not break anything
    a.input(Key::Press);
    a.tick(now += 100);
    a.drawFrame(c);
    a.input(Key::Button);
    a.lock();
    assert(!a.transitioning());
    puts("transition checks passed");
}
