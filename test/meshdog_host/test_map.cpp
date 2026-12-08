#include <math.h>
#include "PagerMap.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace pagerui;
static lgfx::LGFX_Sprite c;
static int shots = 0;
static void shot(App &a, const char *name, uint32_t &t)
{
    for (int i = 0; i < 12; i++) { // let tiles fill in and animations finish
        t += 100;
        a.tick(t);
        a.drawFrame(c);
    }
    char p[64];
    snprintf(p, sizeof(p), "m_%02d_%s.ppm", shots++, name);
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
    int count() override { return 6; }
    bool node(int i, NodeInfo &o, bool full) override
    {
        if (i == 0)
            return false;
        o = NodeInfo();
        o.num = 0x100 + i;
        snprintf(o.longName, sizeof(o.longName), "Summit %d", i);
        snprintf(o.shortName, sizeof(o.shortName), "SM%d", i);
        o.lastHeard = 1764800000 - i * 600;
        o.hasPos = i != 5;
        o.lat = 455000000 + i * 90000 * (i % 2 ? 1 : -1);
        o.lon = -1226500000 + i * 120000;
        return true;
    }
    bool find(uint32_t num, NodeInfo &o, bool full) override { return node(num - 0x100, o, full); }
    uint32_t now() override { return 1764800000; }
    bool ourPosition(int32_t &lat, int32_t &lon) override
    {
        lat = 455000000;
        lon = -1226500000;
        return true;
    }
    bool imperial() override { return false; }
    void act(uint32_t, NodeAction, char *note, size_t n) override { note[0] = 0; }
    void traceroute(uint32_t, char *buf, size_t) override { buf[0] = 0; }
    void scan(char *note, size_t) override { note[0] = 0; }
};
struct Tiles : TileSource {
    uint8_t data[20000];
    size_t size = 0;
    int reads = 0;
    Tiles()
    {
        FILE *f = fopen("tile.png", "rb");
        size = fread(data, 1, sizeof(data), f);
        fclose(f);
    }
    bool tile(int z, int x, int y, uint8_t *buf, size_t cap, size_t &len, bool &png) override
    {
        reads++;
        if (z > 14 || size > cap)
            return false; // nothing at high zoom: the grid shows instead
        memcpy(buf, data, size);
        len = size;
        png = true;
        return true;
    }
    int dlZ = 0;
    double dlLat = 0, dlLon = 0;
    bool download(int z, double lat, double lon, char *note, size_t n) override
    {
        dlZ = z, dlLat = lat, dlLon = lon;
        snprintf(note, n, "getting 412 tiles, zoom 9-16");
        return true;
    }
};
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    static lgfx::LGFX_Sprite bg;
    bg.setColorDepth(16);
    assert(bg.createSprite(480, 222));
    static uint8_t buf[96 * 1024];
    Fake nodes;
    Tiles tiles;
    MapView map(nodes, &tiles, &bg, buf, sizeof(buf));
    Nodes list(nodes);
    App a;
    a.map = &map;
    a.nodes = &list;
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.clock, "9:41");
    a.model.signal = 2;
    uint32_t t = 1000;
    a.input(Key::Press);
    a.input(Key::Char, 'g');
    assert(a.screen() == Screen::Map);
    shot(a, "tiles", t);
    assert(map.placed() == 4 && tiles.reads > 0 && tiles.reads <= 6);
    a.input(Key::Prev);
    a.input(Key::Prev);
    assert(map.zoom() == 11);
    shot(a, "zoomed_out", t);
    a.input(Key::Char, 'n');
    assert(map.selected() != 0);
    shot(a, "selected", t);
    for (int i = 0; i < 4; i++)
        a.input(Key::Next);
    shot(a, "grid", t); // z15: no tiles, rings around us
    a.input(Key::Char, 'd');
    a.input(Key::Char, 'c'); // back to us, nothing selected
    assert(map.selected() == 0);
    // t: tiles for the area in view, centred on us at the zoom shown
    a.input(Key::Char, 't');
    assert(tiles.dlZ == map.zoom() && fabs(tiles.dlLat - 45.5) < 0.001 && fabs(tiles.dlLon + 122.65) < 0.001);
    shot(a, "get_tiles", t);
    a.input(Key::Char, 'n');
    const int before = tiles.reads;
    a.input(Key::Press); // details of the selected node
    assert(a.screen() == Screen::Nodes && list.depth() == 1);
    (void)before;
    // fuzz
    for (int i = 0; i < 6000; i++) {
        if (a.screen() != Screen::Map) {
            a.input(Key::Back);
            a.input(Key::Back);
            a.input(Key::Char, 'g');
            continue;
        }
        const int r = i * 7919 % 100;
        a.input(r < 25 ? Key::Next : r < 50 ? Key::Prev : r < 55 ? Key::Press : Key::Char, "wasdnc"[i % 6]);
        if (i % 5 == 0) {
            t += 50;
            a.tick(t);
            a.drawFrame(c);
        }
    }
    puts("map checks passed");
}
