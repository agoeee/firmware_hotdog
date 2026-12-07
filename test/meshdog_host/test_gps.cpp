// The GPS screen: coordinates and compass formatting, the screen off, searching, with a fix (metric and
// imperial), with a fixed position, and sending the position.
#include "PagerGps.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace pagerui;
static lgfx::LGFX_Sprite c;
static int shots = 0;
static void shot(App &a, const char *name, uint32_t t)
{
    a.tick(t);
    a.drawFrame(c);
    char p[64];
    snprintf(p, sizeof(p), "g_%02d_%s.ppm", shots++, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n480 222\n255\n");
    for (int y = 0; y < 222; y++)
        for (int x = 0; x < 480; x++) {
            auto px = c.readPixelRGB(x, y);
            uint8_t v[3] = {px.r, px.g, px.b};
            fwrite(v, 1, 3, f);
        }
    fclose(f);
}
struct Fake : GpsBackend {
    GpsInfo info;
    bool imp = false;
    int sends = 0;
    void read(GpsInfo &out) override { out = info; }
    bool imperial() override { return imp; }
    void sendPosition(char *note, size_t n) override
    {
        sends++;
        snprintf(note, n, "position sent to the mesh");
    }
};
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    char b[32];
    coordinate(455123000, true, b, sizeof(b));
    assert(!strcmp(b, "45.51230 N"));
    coordinate(-1226765000, false, b, sizeof(b));
    assert(!strcmp(b, "122.67650 W"));
    coordinate(-5000, true, b, sizeof(b)); // just south of the equator keeps its sign
    assert(!strcmp(b, "0.00050 S"));
    assert(!strcmp(compassPoint(0), "N") && !strcmp(compassPoint(44), "NE") && !strcmp(compassPoint(359), "N") &&
           !strcmp(compassPoint(200), "S"));

    Fake fake;
    Gps gpsScreen(fake);
    App a;
    a.gps = &gpsScreen;
    strcpy(a.model.name, "Base Camp");
    a.input(Key::Press);
    a.input(Key::Char, 'p');
    assert(a.screen() == Screen::Gps);
    fake.info.present = true;
    shot(a, "off", 1000);
    fake.info.enabled = true;
    fake.info.satellites = 3;
    shot(a, "searching", 2000);
    fake.info = GpsInfo();
    fake.info.present = fake.info.enabled = fake.info.fix = true;
    fake.info.fixType = 3;
    fake.info.satellites = 9;
    fake.info.hdop = 110;
    fake.info.lat = 455123000;
    fake.info.lon = -1226765000;
    fake.info.alt = 182;
    fake.info.speedKmh = 6;
    fake.info.track = 4500000; // 45 degrees
    fake.info.fixAgeMs = 900;
    shot(a, "fix", 3000);
    fake.imp = true;
    shot(a, "fix_imperial", 3100);
    a.input(Key::Press);
    assert(fake.sends == 1 && strstr(gpsScreen.notice(), "sent"));
    shot(a, "sent", 3200);
    fake.info = GpsInfo();
    fake.info.fixed = true;
    fake.info.lat = 455123000;
    fake.info.lon = -1226765000;
    shot(a, "fixed", 8000);
    a.input(Key::Back);
    assert(a.screen() == Screen::Home);
    puts("gps checks passed");
    return 0;
}
