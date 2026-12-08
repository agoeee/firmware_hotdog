// Signal Hunt: the live SNR / RSSI screen. Checks picking a node, pinging, marks and clearing, and draws
// the screen empty, with packets, filtered to one node, and with a ping answer.
#include "PagerHunt.h"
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
    snprintf(p, sizeof(p), "h_%02d_%s.ppm", shots++, name);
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
// Three nodes: 0x1a2b0101 "BASE", 0x33440202 "HILL", and 0x55660303 "TOWR"
struct Fake : NodesBackend {
    uint32_t traced = 0;
    int count() override { return 4; }
    bool node(int i, NodeInfo &o, bool full) override
    {
        static const uint32_t nums[] = {0, 0x1a2b0101, 0x33440202, 0x55660303};
        static const char *const names[] = {"", "BASE", "HILL", "TOWR"};
        if (i <= 0 || i > 3)
            return false;
        o = NodeInfo();
        o.num = nums[i];
        snprintf(o.shortName, sizeof(o.shortName), "%s", names[i]);
        return true;
    }
    bool find(uint32_t num, NodeInfo &o, bool full) override
    {
        for (int i = 1; i <= 3; i++)
            if (node(i, o, full) && o.num == num)
                return true;
        return false;
    }
    uint32_t now() override { return 0; }
    bool ourPosition(int32_t &, int32_t &) override { return false; }
    bool imperial() override { return false; }
    void act(uint32_t num, NodeAction a, char *note, size_t n) override
    {
        if (a == NodeAction::Traceroute)
            traced = num;
        snprintf(note, n, "tracing...");
    }
    void traceroute(uint32_t, char *buf, size_t) override { buf[0] = 0; }
    void scan(char *note, size_t) override { note[0] = 0; }
};
static HuntSample sample(uint32_t at, uint32_t from, float snr, int rssi, int hops, uint8_t tx)
{
    HuntSample s;
    s.at = at;
    s.from = from;
    s.snr = snr;
    s.rssi = (int16_t)rssi;
    s.hops = (int8_t)hops;
    s.tx = tx;
    return s;
}
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    Fake nodes;
    HuntLog log;
    Hunt hunt(log, nodes);
    App a;
    a.hunt = &hunt;
    strcpy(a.model.name, "Hot Dog Walker");
    strcpy(a.model.clock, "9:41");
    uint32_t t = 200000;
    a.input(Key::Press);
    a.input(Key::Char, 'h');
    assert(a.screen() == Screen::Hunt);
    shot(a, "empty", t);
    a.input(Key::Press); // nothing picked: no ping
    assert(nodes.traced == 0);

    // A walk away from BASE (direct, getting weaker), with HILL relaying TOWR now and then
    for (int i = 0; i < 40; i++) {
        const uint32_t at = t - 118000 + i * 3000;
        log.add(sample(at, 0x1a2b0101, 9.0f - i * 0.6f, -80 - i, 0, 0x01));
        if (i % 6 == 0)
            log.add(sample(at + 1000, 0x55660303, 2.5f, -104, 2, 0x02));
    }
    shot(a, "walking", t);
    a.input(Key::Char, 'm');
    assert(hunt.marks() == 1);

    // The wheel picks the newest transmitter first, then the next, then all again
    a.input(Key::Next);
    assert(hunt.filter() == 0x01);
    a.input(Key::Next);
    assert(hunt.filter() == 0x02);
    a.input(Key::Next);
    assert(hunt.filter() == 0);
    a.input(Key::Prev);
    assert(hunt.filter() == 0x02);
    a.input(Key::Press); // HILL only ever relayed: found by its low byte in the node list
    assert(nodes.traced == 0x33440202);
    a.input(Key::Prev);
    assert(hunt.filter() == 0x01);
    shot(a, "only_base", t + 500);
    a.input(Key::Press); // BASE came direct: named in full by its packets
    assert(nodes.traced == 0x1a2b0101);

    HuntPing p;
    p.num = 0x1a2b0101;
    p.at = t + 4000;
    p.up = -6.25f;
    p.down = -14.0f;
    p.hasUp = true;
    log.ping(p);
    shot(a, "ping_direct", t + 6000);
    p.hopsOut = 1;
    p.hopsBack = 2;
    p.hasUp = false;
    log.ping(p);
    shot(a, "ping_relayed", t + 6000);

    // Nothing from BASE for over two minutes: listening again
    shot(a, "stale", t + 200000);
    a.input(Key::Char, 'c');
    assert(log.count() == 0 && hunt.marks() == 0 && hunt.filter() == 0);
    a.input(Key::Back);
    assert(a.screen() == Screen::Home);

    // A transmitter that names no node we know cannot be pinged: no guessing
    a.input(Key::Char, 'h');
    log.add(sample(t, 0x99990202, 1, -100, 3, 0x02)); // relayed, so it does not name the node itself
    log.add(sample(t, 0x99990101, 1, -100, 3, 0x07)); // byte nobody in the list has
    nodes.traced = 0;
    a.input(Key::Next);
    assert(hunt.filter() == 0x07);
    a.input(Key::Press);
    assert(nodes.traced == 0);

    // Fuzz, including the clock wrapping and the log overflowing
    t = 0xFFFF0000u;
    for (int i = 0; i < 4000; i++) {
        if (a.screen() != Screen::Hunt) {
            a.input(Key::Char, 'h');
            if (a.screen() != Screen::Hunt)
                a.input(Key::Press);
            continue;
        }
        if (i % 3 == 0)
            log.add(sample(t, 0x1000u * (i % 9), -25.0f + (i % 50), -130 + i % 70, (i % 5) - 1, (uint8_t)(i % 11)));
        const int r = i * 7919 % 100;
        a.input(r < 30 ? Key::Next : r < 50 ? Key::Prev : r < 55 ? Key::Press : r < 58 ? Key::Back : Key::Char,
                "mcx"[i % 3]);
        t += 377;
        if (i % 7 == 0) {
            a.tick(t);
            a.drawFrame(c);
        }
    }
    // recording: 'r' starts and stops; the screen shows what the firmware reports
    a.input(Key::Char, 'r');
    assert(log.recording && log.logged == 0);
    log.logged = 12;
    shot(a, "recording", t += 100);
    log.waitingForFix = true;
    shot(a, "recording_no_fix", t += 100);
    a.input(Key::Char, 'r');
    assert(!log.recording);
    // no SD card: recording does not start
    static bool card = false;
    log.cardReady = [] { return card; };
    a.input(Key::Char, 'r');
    assert(!log.recording);
    shot(a, "recording_needs_card", t += 100);
    card = true;
    a.input(Key::Char, 'r');
    assert(log.recording);
    // the card pulled while recording: the firmware stops it, the screen says so once
    log.recording = false;
    log.cardMissing = true;
    a.drawFrame(c);
    assert(!log.cardMissing);
    log.cardReady = nullptr;
    puts("hunt checks passed");
}
