#include "PagerUiCore.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace pagerui;
static lgfx::LGFX_Sprite c;
static void shot(App &a, const char *n, uint32_t t, bool frame = false)
{
    a.tick(t);
    if (frame)
        a.drawFrame(c); // what the device draws: the screen and any message over it
    else
        a.draw(c);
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
    App a;
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.shortName, "BASE");
    strcpy(a.model.channel, "LongFast");
    strcpy(a.model.clock, "9:41");
    strcpy(a.model.date, "Thu, Dec 03");
    a.model.battery = 87;
    a.model.btConnected = true;
    a.model.wifiConnected = true;
    a.model.nodesTotal = 48;
    a.model.nodesOnline = 12;
    assert(a.screen() == Screen::Lock);
    shot(a, "lock.ppm", 500);
    // the battery line: charging, charged, time left, or the name when nothing is known
    {
        char l[48];
        a.batteryLine(l, sizeof(l));
        assert(!strcmp(l, "// meshdog"));
        a.model.battery = 64;
        a.model.charging = a.model.usb = true;
        a.model.minutesToFull = 70;
        a.batteryLine(l, sizeof(l));
        assert(!strcmp(l, "// charging 64%, full in 1 h 10 min"));
        shot(a, "lock_charging.ppm", 500);
        a.model.charging = false;
        a.model.battery = 100;
        a.batteryLine(l, sizeof(l));
        assert(!strcmp(l, "// charged"));
        a.model.usb = false;
        a.model.battery = 87;
        a.model.minutesLeft = 380;
        a.batteryLine(l, sizeof(l));
        assert(!strcmp(l, "// about 6 h 20 min left"));
        a.model.minutesLeft = a.model.minutesToFull = 0xFFFF;
        shot(a, "lock.ppm", 500); // back to the plain lock screen for the day and night checks
    }
    // daytime from 6 am to 6 pm: a different sky; unknown time stays night
    {
        static uint16_t night[480 * 222];
        memcpy(night, c.getBuffer(), sizeof(night));
        a.model.hour = 9;
        shot(a, "lock_day.ppm", 500);
        assert(memcmp(night, c.getBuffer(), sizeof(night)) != 0);
        a.model.hour = 18; // 6 pm is night again
        shot(a, "lock_evening.ppm", 500);
        assert(memcmp(night, c.getBuffer(), sizeof(night)) == 0);
        a.model.hour = -1;
    }
    // keys and wheel turns must not unlock
    a.input(Key::Next);
    a.input(Key::Char, 'm');
    a.input(Key::Back);
    assert(a.screen() == Screen::Lock);
    a.model.unread = 3;
    shot(a, "unread.ppm", 4300);
    a.input(Key::Press);
    assert(a.screen() == Screen::Home);
    shot(a, "home.ppm", 5000);
    a.input(Key::Prev);
    assert(a.selected() == 5 && a.animating()); // wraps to the last of six cards
    for (int t = 5000; t < 7000; t += 30)
        a.tick(t);
    assert(!a.animating());
    a.say("brightness 50%", 7000); // a button shortcut's message shows over the screen, then goes
    assert(a.animating());
    shot(a, "toast.ppm", 7100, true);
    shot(a, "toast_gone.ppm", 10500, true);
    assert(!a.animating());
    a.input(Key::Next);
    a.input(Key::Next);
    assert(a.selected() == 1);
    a.input(Key::Press);
    assert(a.screen() == Screen::Nodes);
    a.input(Key::Back);
    assert(a.screen() == Screen::Home);
    a.input(Key::Char, 'm');
    assert(a.screen() == Screen::Messages && a.model.unread == 0);
    shot(a, "msg.ppm", 8000);
    a.input(Key::Button);
    assert(a.screen() == Screen::Lock);
    a.input(Key::Button);
    assert(a.screen() == Screen::Home);
    strcpy(a.model.pairingPin, "481203");
    shot(a, "pin.ppm", 9000);
    // long text and extreme values must not crash
    memset(a.model.name, 'x', sizeof(a.model.name) - 1);
    a.model.pairingPin[0] = 0;
    a.input(Key::Char, 'm');
    for (int i = 0; i < 2000; i++) {
        a.input((Key)(i % 6), "mnsl?"[i % 5]);
        a.tick(10000 + i * 37);
        a.draw(c);
    }
    // sending only the changed areas must leave the panel identical to the frame, through clipped pushes
    {
        static lgfx::LGFX_Sprite panel;
        panel.setColorDepth(16);
        assert(panel.createSprite(480, 222));
        panel.fillScreen(0);
        static uint16_t shown[480 * 222];
        App b;
        b.model.battery = 50;
        strcpy(b.model.name, "\xF0\x9F\x8C\xAD a very very long node name WWWW");
        long long sent = 0;
        const int frames = 600;
        for (int i = 0; i < frames; i++) {
            if (i == 200)
                b.input(Key::Press);
            if (i > 200 && i % 40 == 0)
                b.input(Key::Next);
            b.tick(100 + i * 80);
            b.draw(c);
            Area r;
            for (int y = 0; y < 222; y += 16) {
                const int rows = 222 - y < 16 ? 222 - y : 16;
                if (changedArea((const uint16_t *)c.getBuffer(), shown, 480, y, rows, r)) {
                    assert(r.x >= 0 && r.y >= y && r.x + r.w <= 480 && r.y + r.h <= y + rows);
                    panel.setClipRect(r.x, r.y, r.w, r.h);
                    c.pushSprite(&panel, 0, 0);
                    if (i && i < 200)
                        sent += r.w * r.h;
                }
            }
            panel.clearClipRect();
            assert(memcmp(panel.getBuffer(), c.getBuffer(), 480 * 222 * 2) == 0);
        }
        printf("lock screen sends %.1f%% of the screen per frame\n", sent * 100.0 / (199.0 * 480 * 222));
        b.lock();
        b.tick(0xFFFFFF00u);
        b.input(Key::Char, 'x');
        b.tick(0x00000100u); // clock wrapped, hint still within its 2.5 s
        shot(b, "wrap.ppm", 0x00000200u);
    }
    {
        drawSplash(c, "tuning the radio...", "v2.8.4.d7e4d33", 0.55f);
        FILE *f = fopen("splash.ppm", "wb");
        fprintf(f, "P6\n480 222\n255\n");
        for (int y = 0; y < 222; y++)
            for (int x = 0; x < 480; x++) {
                auto p = c.readPixelRGB(x, y);
                uint8_t v[3] = {p.r, p.g, p.b};
                fwrite(v, 1, 3, f);
            }
        fclose(f);
    }
    {
        // A download's progress bar along the bottom of any screen but the lock screen, a note above it
        App d;
        strcpy(d.model.name, "Base Camp");
        strcpy(d.model.clock, "9:41");
        d.input(Key::Press);
        d.progress("Downloading map tiles", 42, "353 of 840");
        assert(d.showingProgress());
        shot(d, "progress_tiles.ppm", 1000, true);
        d.progress("Checking for an update", -1);
        d.say("connect to WiFi first", 1100);
        shot(d, "progress_checking.ppm", 1200, true);
        d.progressDone();
        assert(!d.showingProgress());
        d.lock();
        d.progress("Downloading update", 70);
        shot(d, "progress_locked.ppm", 1300, true); // not over the lock screen
    }
    puts("all checks passed");
}
