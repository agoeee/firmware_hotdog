#include "PagerNodes.h"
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
    a.tick(t + 1000); // let any screen-change animation finish
    a.drawFrame(c);
    char p[64];
    snprintf(p, sizeof(p), "n_%02d_%s.ppm", shots++, name);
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
struct Fake : NodesBackend {
    static constexpr uint32_t NOW = 1764800000;
    NodeInfo db[301];
    int n = 301, acts = 0;
    NodeAction last;
    Fake()
    {
        const char *names[] = {"Ridge Runner", "Base Camp",   "Fire Tower", "Creek Side",
                               "Summit Relay", "Trail Angel", "Mule Deer"};
        for (int i = 0; i < n; i++) {
            NodeInfo &d = db[i];
            d.num = 0x1000 + i * 7;
            snprintf(d.longName, sizeof(d.longName), "%s %d", names[i % 7], i);
            snprintf(d.shortName, sizeof(d.shortName), "%c%c%02d", names[i % 7][0], names[i % 7][1], i % 100);
            d.lastHeard = i == 0 ? NOW : NOW - i * 97;
            d.hops = i % 4;
            d.hasSnr = true;
            d.snr = 6.5f - i % 10;
            d.hw = 103;
            d.favorite = i == 250;
            d.ignored = i == 3;
        }
    }
    int count() override { return n; }
    bool node(int i, NodeInfo &o, bool full) override
    {
        if (i == 0) // our own
            return false;
        o = db[i];
        if (full) {
            o.hasPos = true;
            o.lat = 455000000 + i * 1000;
            o.lon = -1226000000;
            o.alt = 120;
            o.hasMetrics = true;
            o.battery = 76;
            o.voltage = 3.91f;
            o.chUtil = 12.5f;
            o.airUtil = 1.2f;
            o.uptime = 90000;
            strcpy(o.status, "on the trail");
        }
        return true;
    }
    bool find(uint32_t num, NodeInfo &o, bool full) override
    {
        for (int i = 1; i < n; i++)
            if (db[i].num == num)
                return node(i, o, full);
        return false;
    }
    uint32_t now() override { return NOW; }
    bool ourPosition(int32_t &lat, int32_t &lon) override
    {
        lat = 454800000;
        lon = -1226500000;
        return true;
    }
    bool imperial() override { return true; }
    void act(uint32_t num, NodeAction a, char *note, size_t sz) override
    {
        acts++;
        last = a;
        snprintf(note, sz, "done");
        if (a == NodeAction::Remove)
            for (int i = 1; i < n; i++)
                if (db[i].num == num) {
                    db[i] = db[--n];
                    break;
                }
    }
    int scans = 0;
    void scan(char *note, size_t sz) override
    {
        scans++;
        snprintf(note, sz, "asked nearby nodes to reply");
    }
    void traceroute(uint32_t num, char *buf, size_t sz) override
    {
        snprintf(buf, sz, "%s", acts ? "Base Camp > Summit Relay (6.2dB)\nSummit Relay > Ridge Runner 1 (-3.0dB)" : "");
    }
};
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    Fake fake;
    Nodes nodes(fake);
    App a;
    a.nodes = &nodes;
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.clock, "9:41");
    a.input(Key::Press);
    a.input(Key::Char, 'n');
    assert(a.screen() == Screen::Nodes);
    shot(a, "list", 5000);
    assert(nodes.shown() == 300);
    // favourite first, then most recently heard
    NodeInfo first;
    fake.find(nodes.selectedNode(), first, false);
    assert(first.favorite);
    // "Scan for nodes" sits above the first node
    a.input(Key::Prev);
    assert(nodes.selectedNode() == 0);
    a.input(Key::Press);
    assert(fake.scans == 1 && strstr(nodes.notice(), "nearby"));
    shot(a, "scan", 5100);
    a.input(Key::Next);
    assert(nodes.selectedNode() == first.num);
    a.input(Key::Next);
    NodeInfo second;
    fake.find(nodes.selectedNode(), second, false);
    assert(strcmp(second.longName, "Base Camp 1") == 0);
    // find by typing
    a.input(Key::Char, 'f');
    a.input(Key::Char, 'i');
    a.input(Key::Char, 'r');
    shot(a, "find", 7000);
    assert(nodes.shown() > 0 && nodes.shown() < 60);
    a.input(Key::Back);
    a.input(Key::Back);
    a.input(Key::Back);
    assert(nodes.shown() == 300 && a.screen() == Screen::Nodes);
    // details
    a.input(Key::Press);
    assert(nodes.depth() == 1);
    shot(a, "detail", 9000);
    a.input(Key::Next);  // past Send message
    a.input(Key::Press); // traceroute
    assert(fake.acts == 1 && fake.last == NodeAction::Traceroute);
    // every other action on the list reaches the firmware, in order
    {
        static const NodeAction rest[] = {NodeAction::RequestPosition, NodeAction::RequestInfo, NodeAction::Favorite,
                                          NodeAction::Mute, NodeAction::Ignore};
        for (NodeAction want : rest) {
            a.input(Key::Next);
            a.input(Key::Press);
            assert(fake.last == want && nodes.depth() == 1);
        }
        fake.acts = 1;
    }
    for (int i = 0; i < 16; i++)
        a.input(Key::Next);
    shot(a, "detail_more", 10000);
    for (int i = 0; i < 40; i++)
        a.input(Key::Next);
    shot(a, "detail_route", 11000);
    for (int i = 0; i < 60; i++)
        a.input(Key::Prev);
    for (int i = 0; i < 7; i++)
        a.input(Key::Next); // Remove
    a.input(Key::Press);
    shot(a, "confirm_remove", 12000);
    assert(fake.acts == 1);
    a.input(Key::Press);
    assert(fake.acts == 2 && fake.last == NodeAction::Remove && nodes.depth() == 0);
    shot(a, "after_remove", 15000);
    assert(nodes.shown() == 299);
    // Large text
    {
        largeText = true;
        App big;
        big.nodes = &nodes;
        big.input(Key::Press);
        big.input(Key::Char, 'n');
        shot(big, "large_list", 20000);
        big.input(Key::Press);
        shot(big, "large_detail", 20100);
        big.input(Key::Back);
        largeText = false;
    }
    // random use never breaks anything
    for (int i = 0; i < 20000; i++) {
        const int r = i * 7919 % 100;
        const Key k = r < 40 ? Key::Next : r < 55 ? Key::Prev : r < 70 ? Key::Press : r < 80 ? Key::Back : Key::Char;
        if (a.screen() != Screen::Nodes)
            a.input(Key::Char, 'n');
        else
            a.input(k, "abcrt1"[i % 6]);
        if (i % 9 == 0) {
            a.tick(20000 + i * 13);
            a.drawFrame(c);
        }
    }
    float m, b;
    distanceBearing(0, 0, 0, 10000000, m, b); // 1 degree east on the equator
    assert(m > 111000 && m < 111400 && b > 89.9f && b < 90.1f);
    distanceBearing(0, 1799000000, 0, -1799000000, m, b); // 0.2 degrees, over the date line
    assert(m > 22000 && m < 22400 && b > 89.9f && b < 90.1f);
    // a search that matched nothing puts the selection back on a node once it is widened
    nodes.open();
    for (const char *p = "zzzz"; *p; p++)
        nodes.input(Key::Char, *p, 900000);
    assert(nodes.shown() == 0);
    for (int i = 0; i < 4; i++)
        nodes.input(Key::Back, 0, 900000);
    assert(nodes.shown() > 0 && nodes.selectedNode() != 0);
    puts("node checks passed");
}
