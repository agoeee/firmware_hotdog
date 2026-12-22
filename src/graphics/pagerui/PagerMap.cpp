#if defined(PAGER_UI)
#include "PagerMap.h"
#include "PagerUiDraw.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr int TOP = 18; // below the status bar
constexpr int MIN_Z = 2, MAX_Z = 18;
constexpr int TILE = 256;

double metresPerPixel(int32_t lat, int z)
{
    return 156543.03392 * cos(lat / 1e7 * M_PI / 180) / (double)(1L << z);
}
} // namespace

void MapView::project(int32_t lat, int32_t lon, double &px, double &py) const
{
    const double world = TILE * (double)(1L << _z);
    double la = lat / 1e7;
    la = la > 85.0511 ? 85.0511 : la < -85.0511 ? -85.0511 : la;
    const double s = sin(la * M_PI / 180);
    px = (lon / 1e7 + 180) / 360 * world;
    py = (0.5 - log((1 + s) / (1 - s)) / (4 * M_PI)) * world;
}

void MapView::toScreen(int32_t lat, int32_t lon, int &x, int &y) const
{
    double px, py;
    project(lat, lon, px, py);
    const double world = TILE * (double)(1L << _z);
    const double dx = px - _cx; // the short way round, so a node just across the date line shows
    x = (int)lround(dx > world / 2 ? dx - world : dx < -world / 2 ? dx + world : dx) + WIDTH / 2;
    y = (int)lround(py - _cy) + TOP + (HEIGHT - TOP) / 2;
}

void MapView::centerOn(int32_t lat, int32_t lon)
{
    project(lat, lon, _cx, _cy);
    _centred = true;
}

void MapView::keepOnWorld()
{
    const double world = TILE * (double)(1L << _z);
    _cx = _cx < 0 ? _cx + world : _cx >= world ? _cx - world : _cx;
    _cy = _cy < 0 ? 0 : _cy > world ? world : _cy;
}

void MapView::open()
{
    _refreshed = false;
    _centred = false;
    _sel = -1;
    _viewZ = -1;
}

void MapView::refresh(uint32_t now)
{
    _refreshedAt = now;
    _refreshed = true;
    const uint32_t keep = selected();
    _haveUs = _nodes.ourPosition(_usLat, _usLon);
    _count = 0;
    NodeInfo n;
    const int total = _nodes.count();
    for (int i = 0; i < total && _count < MAX; i++) {
        if (!_nodes.node(i, n, true) || !n.hasPos || n.ignored)
            continue;
        Point &p = _pts[_count++];
        p.num = n.num;
        p.lat = n.lat;
        p.lon = n.lon;
        memcpy(p.shortName, n.shortName, sizeof(p.shortName));
    }
    _sel = -1;
    for (int i = 0; i < _count; i++)
        if (_pts[i].num == keep)
            _sel = i;
    if (!_centred) {
        if (_haveUs)
            centerOn(_usLat, _usLon);
        else if (_count)
            centerOn(_pts[0].lat, _pts[0].lon);
    }
}

// Draws the background tiles for the current view, one per call, so a slow card never stalls the UI.
void MapView::renderTiles()
{
    if (!_bg || !_bg->getBuffer())
        return;
    auto floorDiv = [](long v) { return v >= 0 ? v / TILE : (v - TILE + 1) / TILE; };
    const long left = (long)floor(_cx) - WIDTH / 2, top = (long)floor(_cy) - (HEIGHT - TOP) / 2;
    const long tx0 = floorDiv(left), ty0 = floorDiv(top);
    const int cols = (int)(floorDiv(left + WIDTH - 1) - tx0 + 1);
    const int rows = (int)(floorDiv(top + HEIGHT - TOP - 1) - ty0 + 1);
    if (_viewZ != _z || left != _viewX || top != _viewY) { // a new view: start over
        _viewZ = _z;
        _viewX = left;
        _viewY = top;
        _bg->fillScreen(rgb(*_bg, BG));
        _pending = _tiles && _buf ? cols * rows : 0;
        _next = 0;
        _anyTile = false;
    }
    if (_pending <= 0)
        return;
    const int i = _next++;
    _pending--;
    const long tx = tx0 + i % cols, ty = ty0 + i / cols;
    const long n = 1L << _z;
    if (ty < 0 || ty >= n)
        return;
    const long wx = ((tx % n) + n) % n; // wrap round the date line
    size_t len = 0;
    bool png = false;
    if (!_tiles->tile(_z, (int)wx, (int)ty, _buf, _cap, len, png) || !len)
        return;
    const int sx = (int)(tx * TILE - left), sy = (int)(ty * TILE - top) + TOP;
    if (png)
        _bg->drawPng(_buf, len, sx, sy);
    else
        _bg->drawJpg(_buf, len, sx, sy);
    _anyTile = true;
}

// Without tiles: a dim grid and rings at round distances around us.
void MapView::drawGrid(lgfx::LGFXBase &g)
{
    const int cxs = WIDTH / 2, cys = TOP + (HEIGHT - TOP) / 2;
    for (int x = ((cxs - (int)fmod(_cx, 40)) % 40); x < WIDTH; x += 40)
        g.drawFastVLine(x, TOP, HEIGHT - TOP, rgb(g, PANEL));
    for (int y = TOP + ((cys - TOP - (int)fmod(_cy, 40)) % 40); y < HEIGHT; y += 40)
        g.drawFastHLine(0, y, WIDTH, rgb(g, PANEL));
    if (!_haveUs)
        return;
    int ux, uy;
    toScreen(_usLat, _usLon, ux, uy);
    const double mpp = metresPerPixel(_usLat, _z);
    static const double steps[] = {50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000, 250000, 500000, 1000000};
    double step = steps[0];
    for (double s : steps)
        if (s / mpp >= 45) {
            step = s;
            break;
        }
    for (int k = 1; k <= 4; k++) {
        const int r = (int)(step * k / mpp);
        if (r > 600)
            break;
        g.drawCircle(ux, uy, r, rgb(g, LINE));
        char b[16];
        const double d = step * k;
        if (d >= 1000)
            snprintf(b, sizeof(b), "%g km", d / 1000);
        else
            snprintf(b, sizeof(b), "%g m", d);
        text(g, b, ux + 3, uy - r + 2, ACCENT_DIM);
    }
}

bool MapView::input(Key k, char c, uint32_t now)
{
    const double step = (HEIGHT - TOP) / 3.0;
    switch (k) {
    case Key::Next: // zoom in, keeping the centre
    case Key::Prev: {
        const int z = k == Key::Next ? (_z < MAX_Z ? _z + 1 : _z) : (_z > MIN_Z ? _z - 1 : _z);
        const double f = pow(2.0, z - _z);
        _cx *= f;
        _cy *= f;
        _z = z;
        break;
    }
    case Key::Char:
        if (c == 'w')
            _cy -= step;
        else if (c == 's')
            _cy += step;
        else if (c == 'a')
            _cx -= step;
        else if (c == 'd')
            _cx += step;
        if (strchr("wasd", c)) {
            keepOnWorld();
        } else if (c == 'c' && _haveUs) {
            centerOn(_usLat, _usLon);
            _sel = -1;
        } else if (c == 't' && _tiles) { // get tiles for this area over WiFi
            const double world = TILE * (double)(1L << _z);
            const double lon = _cx / world * 360 - 180;
            const double lat = atan(sinh(M_PI * (1 - 2 * _cy / world))) * 180 / M_PI;
            _tiles->download(_z, lat, lon, _note, sizeof(_note));
            _noteAt = now;
        } else if (c == 'n' && _count) { // next node with a position
            _sel = (_sel + 1) % _count;
            centerOn(_pts[_sel].lat, _pts[_sel].lon);
        }
        break;
    case Key::Press:
        if (_sel >= 0 && _sel < _count)
            _request = _pts[_sel].num;
        break;
    case Key::Back:
    case Key::Cancel:
        return false;
    default:
        break;
    }
    return true;
}

void MapView::draw(lgfx::LGFXBase &g, uint32_t now)
{
    if (!_refreshed || now - _refreshedAt > 3000)
        refresh(now);
    renderTiles();
    if (_bg && _bg->getBuffer() && _tiles && _buf)
        g.pushImage(0, 0, WIDTH, HEIGHT, (const lgfx::swap565_t *)_bg->getBuffer());
    if (!_anyTile)
        drawGrid(g);

    if (!_haveUs && !_count) {
        text(g, "no positions yet", WIDTH / 2, 90, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
        text(g, "nodes appear here once they share where they are", WIDTH / 2, 110, LINE, &fonts::Font2,
             lgfx::textdatum_t::top_center);
    }

    g.setClipRect(0, TOP, WIDTH, HEIGHT - TOP);
    for (int i = 0; i < _count; i++) {
        int x, y;
        toScreen(_pts[i].lat, _pts[i].lon, x, y);
        if (x < -30 || x > WIDTH + 30 || y < TOP - 20 || y > HEIGHT + 20)
            continue;
        const bool sel = i == _sel;
        g.fillCircle(x, y, 3, rgb(g, badgeColor(_pts[i].num)));
        if (sel)
            g.drawCircle(x, y, 8, rgb(g, 0xffffff));
        if (_z >= 9 || sel) {
            char sn[8];
            ascii(_pts[i].shortName, sn, sizeof(sn));
            g.setFont(&fonts::Font0);
            const int w = g.textWidth(sn) + 6;
            g.fillRoundRect(x + 5, y - 13, w, 11, 3, rgb(g, sel ? 0xffffff : badgeColor(_pts[i].num)));
            g.setTextColor(rgb(g, BG));
            g.setTextDatum(lgfx::textdatum_t::top_left);
            g.drawString(sn, x + 8, y - 11);
        }
    }
    if (_haveUs) { // us: a ring with a dot
        int x, y;
        toScreen(_usLat, _usLon, x, y);
        g.drawCircle(x, y, 7, rgb(g, ACCENT));
        g.drawCircle(x, y, 6, rgb(g, ACCENT));
        g.fillCircle(x, y, 3, rgb(g, ACCENT));
    }
    g.clearClipRect();

    // Scale bar and zoom, bottom left
    const int32_t refLat = _haveUs ? _usLat : _count ? _pts[0].lat : 0;
    const double mpp = metresPerPixel(refLat, _z);
    static const double nice[] = {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000};
    double len = nice[0];
    for (double s : nice)
        if (s / mpp <= 120)
            len = s;
    const int px = (int)(len / mpp);
    g.fillRect(6, HEIGHT - 22, px + 64, 18, rgb(g, BG));
    g.drawFastHLine(10, HEIGHT - 9, px, rgb(g, TEXT));
    g.drawFastVLine(10, HEIGHT - 13, 5, rgb(g, TEXT));
    g.drawFastVLine(10 + px, HEIGHT - 13, 5, rgb(g, TEXT));
    char b[24];
    if (len >= 1000)
        snprintf(b, sizeof(b), "%g km  z%d", len / 1000, _z);
    else
        snprintf(b, sizeof(b), "%g m  z%d", len, _z);
    text(g, b, 14 + px, HEIGHT - 20, TEXT);

    // The selected node, or how to get around, bottom right
    char info[96];
    if (_sel >= 0 && _sel < _count) {
        NodeInfo n;
        if (_nodes.find(_pts[_sel].num, n, false)) {
            char dist[24] = "";
            if (_haveUs) {
                float m, br;
                distanceBearing(_usLat, _usLon, _pts[_sel].lat, _pts[_sel].lon, m, br);
                distanceText(m, _nodes.imperial(), dist, sizeof(dist));
            }
            char when[16] = "";
            const uint32_t t = _nodes.now();
            if (n.lastHeard && t >= n.lastHeard)
                ago(t - n.lastHeard, when, sizeof(when));
            snprintf(info, sizeof(info), "%s  %s  %s%s  press: details", n.longName, dist, when,
                     when[0] ? " ago" : "not heard yet");
        } else {
            info[0] = 0;
        }
    } else {
        snprintf(info, sizeof(info), "wheel: zoom  wasd: move  n: node  c: me  t: tiles");
    }
    char clean[96];
    ascii(info, clean, sizeof(clean));
    g.setFont(&fonts::Font2);
    fit(g, clean, WIDTH - px - 100);
    const int w = g.textWidth(clean);
    g.fillRect(WIDTH - w - 12, HEIGHT - 22, w + 10, 18, rgb(g, BG));
    text(g, clean, WIDTH - 8, HEIGHT - 20, _sel >= 0 ? ACCENT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    if (_note[0] && now - _noteAt < 4000) { // what 't' did
        g.setFont(&fonts::Font2);
        const int nw = g.textWidth(_note) + 12;
        g.fillRoundRect(WIDTH / 2 - nw / 2, TOP + 2, nw, 18, 4, rgb(g, BG));
        text(g, _note, WIDTH / 2, TOP + 3, ACCENT, &fonts::Font2, lgfx::textdatum_t::top_center);
    } else if (_tiles && !_anyTile && _pending <= 0 && (_haveUs || _count)) {
        text(g, "no map tiles here - t: get them over WiFi", WIDTH / 2, TOP + 4, LINE, &fonts::Font2,
             lgfx::textdatum_t::top_center);
    }
}

} // namespace pagerui
#endif
