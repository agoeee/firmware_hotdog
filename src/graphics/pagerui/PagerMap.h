// The map: our position and every node that shares one, over offline tiles from the SD card
// (/tiles/{z}/{x}/{y}.png or .jpg, the layout Squatch uses), or a distance grid without them.
#pragma once
#include "PagerNodes.h"
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{

class TileSource
{
  public:
    virtual ~TileSource() = default;
    // Reads one tile's file into buf. False if there is none or it does not fit.
    virtual bool tile(int z, int x, int y, uint8_t *buf, size_t cap, size_t &len, bool &png) = 0;
    // Fetches tiles around a point seen at zoom z (over WiFi, in the background); note says what happens
    virtual bool download(int z, double lat, double lon, char *note, size_t n)
    {
        (void)z, (void)lat, (void)lon;
        if (n)
            note[0] = 0;
        return false;
    }
};

class MapView
{
  public:
    // background: a WIDTH x HEIGHT sprite the tiles are drawn into, kept between frames.
    // tiles and background may be null: then there is only the grid.
    MapView(NodesBackend &nodes, TileSource *tiles, lgfx::LGFX_Sprite *background, uint8_t *tileBuf, size_t tileCap)
        : _nodes(nodes), _tiles(tiles), _bg(background), _buf(tileBuf), _cap(tileCap)
    {
    }

    void open();
    bool input(Key k, char c, uint32_t now); // false: leave the map
    void draw(lgfx::LGFXBase &g, uint32_t now);
    bool animating(uint32_t now) const { return _pending > 0; }
    void reloadTiles() { _viewZ = -1; } // new tiles on the card: draw them again
    uint32_t takeNodeRequest()          // a node whose details the user asked for, once
    {
        const uint32_t n = _request;
        _request = 0;
        return n;
    }

    // For tests
    int zoom() const { return _z; }
    int placed() const { return _count; }
    uint32_t selected() const { return _sel >= 0 && _sel < _count ? _pts[_sel].num : 0; }

  private:
    struct Point {
        uint32_t num;
        int32_t lat, lon;
        char shortName[5];
    };
    void refresh(uint32_t now);
    void centerOn(int32_t lat, int32_t lon);
    void keepOnWorld();                                                   // round the date line, and no further than the poles
    void project(int32_t lat, int32_t lon, double &px, double &py) const; // world pixels at _z
    void toScreen(int32_t lat, int32_t lon, int &x, int &y) const;
    void renderTiles();
    void drawGrid(lgfx::LGFXBase &g);

    NodesBackend &_nodes;
    TileSource *_tiles;
    lgfx::LGFX_Sprite *_bg;
    uint8_t *_buf;
    size_t _cap;

    static constexpr int MAX = 300;
    Point _pts[MAX];
    int _count = 0, _sel = -1;
    uint32_t _refreshedAt = 0;
    bool _refreshed = false;
    bool _haveUs = false;
    int32_t _usLat = 0, _usLon = 0;

    int _z = 13;
    double _cx = 0, _cy = 0; // centre in world pixels at _z
    bool _centred = false;
    // Tile drawing, one tile per frame
    int _pending = 0, _next = 0;
    int _viewZ = -1;
    long _viewX = 0, _viewY = 0; // top-left in world pixels the background was drawn for
    bool _anyTile = false;
    uint32_t _request = 0;
    char _note[64] = "";
    uint32_t _noteAt = 0;
};

} // namespace pagerui
