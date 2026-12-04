#if defined(PAGER_UI)
#include "PagerNodes.h"
#include "PagerSettingsChoices.h"
#include "PagerUiDraw.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pagerui
{
namespace
{

constexpr int ROWS = 7, ROW_H = 20, LIST_Y = 46;
constexpr uint32_t ONLINE_SECS = 2 * 60 * 60; // as the firmware counts a node online

const char *lookup(const Choice *t, size_t n, int v)
{
    for (size_t i = 0; i < n; i++)
        if (t[i].value == v)
            return t[i].label;
    return "?";
}
template <size_t N> const char *lookup(const Choice (&t)[N], int v)
{
    return lookup(t, N, v);
}

bool contains(const char *hay, const char *needle)
{
    if (!needle[0])
        return true;
    for (; *hay; hay++) {
        size_t i = 0;
        while (needle[i] && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (!needle[i])
            return true;
    }
    return false;
}

// A steady colour per node for its badge
uint32_t badgeColor(uint32_t num)
{
    static const uint32_t colors[] = {0x3dffa8, 0x5ec8ff, 0xe6b955, 0xff8fb1, 0xb59dff, 0x8fe388, 0xff9f5e, 0x6fe0d6};
    return colors[(num * 2654435761U) >> 29];
}

const char *compass(float bearing)
{
    static const char *const pts[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return pts[(int)((bearing + 22.5f) / 45.0f) & 7];
}

void distanceText(float m, bool imperial, char *buf, size_t n)
{
    if (imperial) {
        const float ft = m * 3.28084f;
        if (ft < 1000)
            snprintf(buf, n, "%.0f ft", ft);
        else
            snprintf(buf, n, "%.1f mi", m / 1609.34f);
    } else if (m < 1000) {
        snprintf(buf, n, "%.0f m", m);
    } else {
        snprintf(buf, n, "%.1f km", m / 1000);
    }
}

} // namespace

void distanceBearing(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, float &metres, float &bearing)
{
    const double k = M_PI / 180 / 1e7;
    const double p1 = lat1 * k, p2 = lat2 * k, dl = (double)(lon2 - lon1) * k;
    const double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
    metres = (float)(6371000.0 * 2 * atan2(sqrt(a), sqrt(1 - a)));
    const double y = sin(dl) * cos(p2), x = cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl);
    double b = atan2(y, x) * 180 / M_PI;
    if (b < 0)
        b += 360;
    bearing = (float)b;
}

void ago(uint32_t s, char *buf, size_t n)
{
    if (s < 60)
        snprintf(buf, n, "%u s", (unsigned)s);
    else if (s < 3600)
        snprintf(buf, n, "%u min", (unsigned)(s / 60));
    else if (s < 86400)
        snprintf(buf, n, "%u h", (unsigned)(s / 3600));
    else
        snprintf(buf, n, "%u d", (unsigned)(s / 86400));
}

void Nodes::say(const char *msg, uint32_t now)
{
    snprintf(_notice, sizeof(_notice), "%s", msg);
    _noticeAt = now;
    _noticeOn = true;
}

bool Nodes::animating(uint32_t now) const
{
    return _noticeOn && now - _noticeAt < 3000;
}

void Nodes::open()
{
    _detail = false;
    _confirmRemove = false;
    _filter[0] = 0;
    _index = _top = 0;
    _refreshed = false;
}

// Rebuilds the list: favourites first, then the most recently heard.
void Nodes::refresh(uint32_t now)
{
    _refreshedAt = now;
    _refreshed = true;
    const uint32_t keep = _count ? _nums[_index] : 0;
    const uint32_t t = _backend.now();
    static uint32_t heard[MAX];
    static uint8_t fav[MAX];
    _count = _total = _online = 0;
    const int n = _backend.count();
    NodeInfo info;
    for (int i = 0; i < n && _count < MAX; i++) {
        if (!_backend.node(i, info, false))
            continue;
        _total++;
        if (t && info.lastHeard && t - info.lastHeard < ONLINE_SECS)
            _online++;
        if (!contains(info.longName, _filter) && !contains(info.shortName, _filter))
            continue;
        _nums[_count] = info.num;
        heard[_count] = info.lastHeard;
        fav[_count] = info.favorite;
        _count++;
    }
    // Insertion sort keeps it simple; the list is a few hundred at most and sorted every couple of seconds
    for (int i = 1; i < _count; i++) {
        const uint32_t num = _nums[i], h = heard[i];
        const uint8_t f = fav[i];
        int j = i - 1;
        while (j >= 0 && (fav[j] < f || (fav[j] == f && heard[j] < h))) {
            _nums[j + 1] = _nums[j];
            heard[j + 1] = heard[j];
            fav[j + 1] = fav[j];
            j--;
        }
        _nums[j + 1] = num;
        heard[j + 1] = h;
        fav[j + 1] = f;
    }
    // Keep the selection on the same node as the order changes
    _index = 0;
    for (int i = 0; i < _count; i++)
        if (_nums[i] == keep)
            _index = i;
    if (_index < _top)
        _top = _index;
    if (_index >= _top + ROWS)
        _top = _index - ROWS + 1;
    if (_top > (_count > ROWS ? _count - ROWS : 0))
        _top = _count > ROWS ? _count - ROWS : 0;
}

// The detail page: facts about the node, then what can be done with it.
int Nodes::detailRows(const NodeInfo &n, char labels[][24], char values[][64], int max, bool *action)
{
    int r = 0;
    auto row = [&](const char *label, bool isAction, const char *fmt, ...) {
        if (r >= max)
            return;
        snprintf(labels[r], 24, "%s", label);
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(values[r], 64, fmt, ap);
        va_end(ap);
        action[r] = isAction;
        r++;
    };
    const uint32_t t = _backend.now();
    char b[48];
    row("Send message", true, "%s", n.unmessageable ? "not accepted" : "");
    row("Traceroute", true, "%s", "");
    row("Request position", true, "%s", "");
    row("Request user info", true, "%s", "");
    row("Favourite", true, "%s", n.favorite ? "on" : "off");
    row("Mute", true, "%s", n.muted ? "on" : "off");
    row("Ignore", true, "%s", n.ignored ? "on" : "off");
    row("Remove", true, "%s", "");

    row("ID", false, "!%08x", (unsigned)n.num);
    row("Short name", false, "%s", n.shortName);
    row("Hardware", false, "%s", lookup(C_HARDWARE, n.hw));
    row("Role", false, "%s", lookup(C_ROLE, n.role));
    if (n.lastHeard && t >= n.lastHeard) {
        ago(t - n.lastHeard, b, sizeof(b));
        row("Last heard", false, "%s ago%s", b, n.viaMqtt ? " via MQTT" : "");
    } else {
        row("Last heard", false, "%s", n.lastHeard ? "recently" : "never");
    }
    if (n.hops == 0)
        row("Hops", false, "direct%s", "");
    else if (n.hops > 0)
        row("Hops", false, "%d", n.hops);
    else
        row("Hops", false, "unknown%s", "");
    if (n.hasSnr)
        row("SNR", false, "%.1f dB", n.snr);
    if (n.hasMetrics) {
        if (n.battery > 100)
            row("Battery", false, "powered%s", "");
        else if (n.battery >= 0)
            row("Battery", false, "%d%%  %.2f V", n.battery, n.voltage);
        row("Channel use", false, "%.1f%%", n.chUtil);
        row("Airtime (1 h)", false, "%.1f%%", n.airUtil);
        if (n.uptime) {
            ago(n.uptime, b, sizeof(b));
            row("Uptime", false, "%s", b);
        }
    }
    if (n.hasPos) {
        row("Latitude", false, "%.5f", n.lat / 1e7);
        row("Longitude", false, "%.5f", n.lon / 1e7);
        const bool imp = _backend.imperial();
        row("Altitude", false, imp ? "%.0f ft" : "%.0f m", imp ? n.alt * 3.28084 : (double)n.alt);
        int32_t mlat, mlon;
        if (_backend.ourPosition(mlat, mlon)) {
            float m, bearing;
            distanceBearing(mlat, mlon, n.lat, n.lon, m, bearing);
            distanceText(m, imp, b, sizeof(b));
            row("Distance", false, "%s %s (%.0f deg)", b, compass(bearing), bearing);
        }
    } else {
        row("Position", false, "%s", "not shared");
    }
    if (n.status[0])
        row("Status", false, "%s", n.status);
    row("Encryption key", false, "%s", n.hasKey ? "known (DMs are private)" : "not yet received");
    row("Channel", false, "%d", n.channel + 1);

    // The latest traceroute, one hop per line
    char tr[240];
    _backend.traceroute(n.num, tr, sizeof(tr));
    if (tr[0]) {
        char *save = nullptr;
        bool first = true;
        for (char *line = strtok_r(tr, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
            row(first ? "Route" : "", false, "%s", line);
            first = false;
        }
    }
    return r;
}

void Nodes::activateDetail(uint32_t now)
{
    NodeInfo n;
    if (!_backend.find(_detailNum, n, false)) {
        _detail = false;
        return;
    }
    static const NodeAction acts[] = {NodeAction::Message,     NodeAction::Traceroute, NodeAction::RequestPosition,
                                      NodeAction::RequestInfo, NodeAction::Favorite,   NodeAction::Mute,
                                      NodeAction::Ignore,      NodeAction::Remove};
    if (_dIndex >= (int)(sizeof(acts) / sizeof(acts[0])))
        return; // an information row
    const NodeAction a = acts[_dIndex];
    if (a == NodeAction::Message) {
        _chatRequest = _detailNum;
        return;
    }
    if (a == NodeAction::Remove && !_confirmRemove) {
        _confirmRemove = true;
        return;
    }
    char note[64] = "";
    _backend.act(_detailNum, a, note, sizeof(note));
    if (note[0])
        say(note, now);
    if (a == NodeAction::Remove) {
        _detail = false;
        _refreshed = false;
    }
}

bool Nodes::input(Key k, char c, uint32_t now)
{
    if (_detail) {
        if (_confirmRemove) {
            if (k == Key::Press)
                activateDetail(now);
            _confirmRemove = false;
            return true;
        }
        if (k == Key::Next)
            _dIndex++;
        else if (k == Key::Prev && _dIndex > 0)
            _dIndex--;
        else if (k == Key::Press)
            activateDetail(now);
        else if (k == Key::Back || k == Key::Cancel)
            _detail = false;
        return true; // rows are clamped when drawn, since their number depends on the node
    }
    if (k == Key::Next && _index + 1 < _count) {
        _index++;
    } else if (k == Key::Prev && _index > 0) {
        _index--;
    } else if (k == Key::Press && _count) {
        _detail = true;
        _detailNum = _nums[_index];
        _dIndex = _dTop = 0;
    } else if (k == Key::Char) {
        // Typing filters the list by name
        const size_t len = strlen(_filter);
        if (len + 1 < sizeof(_filter) && c != ' ') {
            _filter[len] = c;
            _filter[len + 1] = 0;
            _index = _top = 0;
            refresh(now);
        }
    } else if (k == Key::Back && _filter[0]) {
        _filter[strlen(_filter) - 1] = 0;
        refresh(now);
    } else if (k == Key::Back || k == Key::Cancel) {
        return false;
    }
    if (_index < _top)
        _top = _index;
    if (_index >= _top + ROWS)
        _top = _index - ROWS + 1;
    return true;
}

void Nodes::drawList(lgfx::LGFXBase &g, uint32_t now)
{
    if (!_refreshed || now - _refreshedAt > 2000)
        refresh(now);
    char title[64];
    snprintf(title, sizeof(title), "NODES   %d online, %d known", _online, _total);
    text(g, title, 8, 22, ACCENT);
    if (_filter[0]) {
        char f[32];
        snprintf(f, sizeof(f), "find: %s", _filter);
        text(g, f, WIDTH - 8, 22, AMBER, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));

    if (!_count) {
        text(g, _filter[0] ? "no node matches" : "no other nodes heard yet", WIDTH / 2, 100, DIM, &fonts::Font2,
             lgfx::textdatum_t::top_center);
    }
    const uint32_t t = _backend.now();
    NodeInfo n;
    for (int r = 0; r < ROWS && _top + r < _count; r++) {
        const int i = _top + r;
        if (!_backend.find(_nums[i], n, false))
            continue;
        const int y = LIST_Y + r * ROW_H;
        const bool sel = i == _index;
        if (sel) {
            g.fillRect(0, y - 1, WIDTH, ROW_H, rgb(g, PANEL));
            g.fillRect(0, y - 1, 3, ROW_H, rgb(g, ACCENT));
        }
        // badge with the short name
        g.fillRoundRect(8, y, 44, 17, 4, rgb(g, n.ignored ? LINE : badgeColor(n.num)));
        text(g, n.shortName[0] ? n.shortName : "?", 30, y + 1, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
        char name[40];
        snprintf(name, sizeof(name), "%s%s", n.favorite ? "* " : "", n.longName[0] ? n.longName : "unknown");
        char clean[40];
        ascii(name, clean, sizeof(clean));
        fit(g, clean, 230);
        const bool online = t && n.lastHeard && t - n.lastHeard < ONLINE_SECS;
        text(g, clean, 60, y + 1, n.ignored ? LINE : online ? (sel ? TEXT : TEXT) : DIM);
        char right[40], when[16] = "";
        if (n.lastHeard && t >= n.lastHeard)
            ago(t - n.lastHeard, when, sizeof(when));
        char hops[12];
        if (n.viaMqtt)
            snprintf(hops, sizeof(hops), "mqtt");
        else if (n.hops == 0)
            snprintf(hops, sizeof(hops), "direct");
        else if (n.hops > 0)
            snprintf(hops, sizeof(hops), "%d hop%s", n.hops, n.hops == 1 ? "" : "s");
        else
            hops[0] = 0;
        snprintf(right, sizeof(right), "%s   %s", hops, when);
        text(g, right, WIDTH - 12, y + 1, online ? DIM : LINE, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    if (_count > ROWS) {
        const int trackH = ROWS * ROW_H, barH = trackH * ROWS / _count;
        const int barY = LIST_Y + (trackH - barH) * _top / (_count - ROWS);
        g.fillRect(WIDTH - 3, barY, 2, barH, rgb(g, ACCENT_DIM));
    }
    text(g, "press: details   type: find   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2,
         lgfx::textdatum_t::top_center);
}

void Nodes::drawDetail(lgfx::LGFXBase &g, uint32_t now)
{
    NodeInfo n;
    if (!_backend.find(_detailNum, n, true)) {
        _detail = false;
        drawList(g, now);
        return;
    }
    char title[48];
    snprintf(title, sizeof(title), "%s", n.longName[0] ? n.longName : "unknown node");
    g.fillRoundRect(8, 21, 44, 17, 4, rgb(g, badgeColor(n.num)));
    text(g, n.shortName, 30, 22, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
    text(g, title, 60, 22, ACCENT);
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));

    static char labels[40][24], values[40][64];
    static bool action[40];
    const int rows = detailRows(n, labels, values, 40, action);
    if (_dIndex >= rows)
        _dIndex = rows - 1;
    if (_dIndex < _dTop)
        _dTop = _dIndex;
    if (_dIndex >= _dTop + ROWS)
        _dTop = _dIndex - ROWS + 1;
    for (int r = 0; r < ROWS && _dTop + r < rows; r++) {
        const int i = _dTop + r;
        const int y = LIST_Y + r * ROW_H;
        const bool sel = i == _dIndex;
        if (sel) {
            g.fillRect(0, y - 1, WIDTH, ROW_H, rgb(g, PANEL));
            g.fillRect(0, y - 1, 3, ROW_H, rgb(g, ACCENT));
        }
        const bool danger = action[i] && strcmp(labels[i], "Remove") == 0;
        text(g, labels[i], 10, y + 1, action[i] ? (danger ? RED : ACCENT) : (sel ? TEXT : DIM));
        g.setFont(&fonts::Font2);
        char v[64];
        ascii(values[i], v, sizeof(v));
        fit(g, v, labels[i][0] ? WIDTH - 40 - g.textWidth(labels[i]) : WIDTH - 40);
        uint32_t color = TEXT;
        if (action[i])
            color = strcmp(values[i], "on") == 0 ? ACCENT : DIM;
        text(g, v, WIDTH - 12, y + 1, color, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    if (rows > ROWS) {
        const int trackH = ROWS * ROW_H, barH = trackH * ROWS / rows;
        const int barY = LIST_Y + (trackH - barH) * _dTop / (rows - ROWS);
        g.fillRect(WIDTH - 3, barY, 2, barH, rgb(g, ACCENT_DIM));
    }
    text(g, "press: do it   wheel: more   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2,
         lgfx::textdatum_t::top_center);

    if (_confirmRemove) {
        const int x = 70, w = 340, y = 70, h = 84;
        g.fillRoundRect(x, y, w, h, 6, rgb(g, PANEL));
        g.drawRoundRect(x, y, w, h, 6, rgb(g, AMBER));
        text(g, "Remove this node?", x + w / 2, y + 12, AMBER, &fonts::Font2, lgfx::textdatum_t::top_center);
        text(g, "it comes back when heard again", x + w / 2, y + 34, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);
        text(g, "press: yes   backspace: no", x + w / 2, y + 58, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    }
}

void Nodes::draw(lgfx::LGFXBase &g, uint32_t now)
{
    if (_detail)
        drawDetail(g, now);
    else
        drawList(g, now);
    if (_noticeOn && now - _noticeAt < 3000) {
        g.setFont(&fonts::Font2);
        const int w = g.textWidth(_notice) + 24;
        g.fillRoundRect(WIDTH / 2 - w / 2, 168, w, 20, 6, rgb(g, AMBER));
        text(g, _notice, WIDTH / 2, 170, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
    } else {
        _noticeOn = false;
    }
}

} // namespace pagerui
#endif
