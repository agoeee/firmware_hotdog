#if defined(PAGER_UI)
#include "PagerHunt.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr float GRAPH_LO = -22, GRAPH_HI = 14; // SNR range of the graph, dB

// Traffic-light colours whatever the theme, so a glance says how the link is
uint32_t quality(float margin)
{
    return margin >= 5 ? 0x5ee06a : margin >= 0 ? 0xffc53d : 0xff4f3c;
}

const char *verdict(float margin, int rssi)
{
    switch (signalBars(margin, rssi)) {
    case 4:
        return "strong";
    case 3:
        return "good";
    case 2:
        return "weak";
    default:
        return "at the edge";
    }
}
} // namespace

int Hunt::heardNodes(uint8_t *out, int max) const
{
    int n = 0;
    for (int i = 0; i < _log.count() && n < max; i++) {
        const uint8_t tx = _log.get(i).tx;
        if (!tx)
            continue;
        bool seen = false;
        for (int j = 0; j < n && !seen; j++)
            seen = out[j] == tx;
        if (!seen)
            out[n++] = tx;
    }
    return n;
}

uint32_t Hunt::resolve(uint8_t tx) const
{
    auto &slot = _known[0].tx == tx ? _known[0] : _known[1].tx == tx ? _known[1] : _known[_known[0].version > _known[1].version];
    if (slot.tx == tx && slot.version == _log.version() + 1)
        return slot.num;
    slot = {tx, 0, _log.version() + 1}; // +1: version 0 is a real version, an empty slot is not
    for (int i = 0; i < _log.count(); i++) { // a packet that came direct names the node in full
        const HuntSample &s = _log.get(i);
        if (s.hops == 0 && (s.from & 0xFF) == tx)
            return slot.num = s.from;
    }
    uint32_t found = 0;
    NodeInfo info;
    for (int i = 0; i < _nodes.count(); i++) {
        if (!_nodes.node(i, info, false) || (info.num & 0xFF) != tx)
            continue;
        if (found)
            return slot.num = 0; // two nodes share the byte: cannot tell which
        found = info.num;
    }
    return slot.num = found;
}

void Hunt::name(uint8_t tx, char *out, size_t n) const
{
    NodeInfo info;
    const uint32_t num = resolve(tx);
    if (num && _nodes.find(num, info, false) && info.shortName[0])
        snprintf(out, n, "%s", info.shortName);
    else
        snprintf(out, n, "..%02x", tx);
}

bool Hunt::input(Key k, char c, uint32_t now)
{
    if (k == Key::Back || k == Key::Cancel)
        return false;
    if (k == Key::Next || k == Key::Prev) {
        uint8_t list[16];
        const int n = heardNodes(list, 16);
        int at = 0; // 0 is "all", then the list
        for (int i = 0; i < n; i++)
            if (list[i] == _filter)
                at = i + 1;
        at = (at + (k == Key::Next ? 1 : n)) % (n + 1);
        _filter = at ? list[at - 1] : 0;
        if (!n)
            _note.say("nothing heard yet", now);
    } else if (k == Key::Press) {
        if (!_filter) {
            _note.say("turn the wheel to pick a node to ping", now);
            return true;
        }
        const uint32_t num = resolve(_filter);
        if (!num) {
            _note.say("not sure which node that is", now);
            return true;
        }
        char note[80];
        _nodes.act(num, NodeAction::Traceroute, note, sizeof(note));
        _note.say(note[0] ? note : "ping sent", now);
    } else if (k == Key::Char && c == 'm') {
        if (_marks == MARKS)
            memmove(_mark, _mark + 1, sizeof(_mark) - sizeof(_mark[0]));
        else
            _marks++;
        _mark[_marks - 1] = now;
        _note.say("marked", now);
    } else if (k == Key::Char && c == 'r') {
        if (!_log.recording && _log.cardReady && !_log.cardReady()) {
            _note.say("put in an SD card to record", now);
        } else if ((_log.recording = !_log.recording)) {
            _log.logged = 0;
            _log.waitingForFix = _log.cardMissing = false;
            _note.say("recording to SD: meshdog/coverage.csv", now);
        } else {
            char b[48];
            snprintf(b, sizeof(b), "stopped - %lu points saved", (unsigned long)_log.logged);
            _note.say(b, now);
        }
    } else if (k == Key::Char && c == 'c') {
        _log.clear();
        _marks = 0;
        _filter = 0;
        _note.say("cleared", now);
    }
    return true;
}

void Hunt::drawGraph(lgfx::LGFXBase &g, uint32_t now, int x, int y, int w, int h)
{
    g.drawRect(x, y, w, h, rgb(g, LINE));
    auto yOf = [&](float snr) {
        const float f = (snr - GRAPH_LO) / (GRAPH_HI - GRAPH_LO);
        const int v = y + h - 2 - (int)lroundf((f < 0 ? 0 : f > 1 ? 1 : f) * (h - 4));
        return v;
    };
    auto xOf = [&](uint32_t at) { return x + w - 2 - (int)((uint64_t)(now - at) * (w - 4) / WINDOW_MS); };
    // Where packets stop decoding, and each 30 seconds back
    const int fy = yOf(_log.floor);
    for (int i = x + 2; i < x + w - 2; i += 6)
        g.drawFastHLine(i, fy, 4, rgb(g, quality(-1)));
    for (uint32_t back = 30000; back < WINDOW_MS; back += 30000)
        for (int j = y + 2; j < y + h - 2; j += 4)
            g.drawPixel(xOf(now - back), j, rgb(g, LINE));
    for (int i = 0; i < _marks; i++)
        if (now - _mark[i] < WINDOW_MS)
            g.drawFastVLine(xOf(_mark[i]), y + 1, h - 2, rgb(g, TEXT));
    for (int i = _log.count() - 1; i >= 0; i--) { // oldest first, so the newest stays on top
        const HuntSample &s = _log.get(i);
        if (now - s.at >= WINDOW_MS || !matches(s))
            continue;
        const int px = xOf(s.at), py = yOf(s.snr);
        g.fillRect(px - 1, py - 1, 3, 3, rgb(g, quality(s.snr - _log.floor)));
    }
    char b[8];
    snprintf(b, sizeof(b), "%+d", (int)GRAPH_HI);
    text(g, b, x + 3, y + 2, DIM, &fonts::Font0);
    snprintf(b, sizeof(b), "%d", (int)GRAPH_LO);
    text(g, b, x + 3, y + h - 10, DIM, &fonts::Font0);
    text(g, "2 min", x + 3, y + h + 2, DIM, &fonts::Font0);
    text(g, "now", x + w - 1, y + h + 2, DIM, &fonts::Font0, lgfx::textdatum_t::top_right);
}

void Hunt::draw(lgfx::LGFXBase &g, uint32_t now)
{
    text(g, "SIGNAL HUNT", 8, 22, ACCENT);
    if (_log.cardMissing && !_log.recording) { // the card went away while recording
        _log.cardMissing = false;
        char b[56];
        snprintf(b, sizeof(b), "SD card gone - stopped, %lu points saved", (unsigned long)_log.logged);
        _note.say(b, now);
    }
    if (_log.recording) { // a red dot and how many points are on the card
        char rec[32];
        if (_log.waitingForFix)
            snprintf(rec, sizeof(rec), "REC %lu  no GPS fix", (unsigned long)_log.logged);
        else
            snprintf(rec, sizeof(rec), "REC %lu", (unsigned long)_log.logged);
        g.fillCircle(122, 29, 4, rgb(g, 0xff3b3b));
        text(g, rec, 130, 22, _log.waitingForFix ? AMBER : TEXT);
    }
    char who[24] = "all nodes";
    if (_filter) {
        char n[12];
        name(_filter, n, sizeof(n));
        snprintf(who, sizeof(who), "only %s", n);
    }
    char head[40];
    snprintf(head, sizeof(head), "< %s >", who);
    text(g, head, 472, 22, _filter ? TEXT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    g.drawFastHLine(0, 39, WIDTH, rgb(g, LINE));

    // The newest matching packet, and figures over the window
    const HuntSample *last = nullptr;
    float lo = 1e9f, hi = -1e9f, sum = 0;
    int count = 0;
    for (int i = 0; i < _log.count(); i++) {
        const HuntSample &s = _log.get(i);
        if (now - s.at >= WINDOW_MS)
            break;
        if (!matches(s))
            continue;
        if (!last)
            last = &s;
        lo = fminf(lo, s.snr);
        hi = fmaxf(hi, s.snr);
        sum += s.snr;
        count++;
    }

    char b[64];
    if (last) {
        const float margin = last->snr - _log.floor;
        const uint32_t color = quality(margin);
        snprintf(b, sizeof(b), "%.1f", last->snr);
        text(g, b, 8, 48, color, &fonts::Font7);
        text(g, "dB SNR", 8 + g.textWidth(b) + 6, 76, DIM);
        snprintf(b, sizeof(b), "%d dBm", last->rssi);
        text(g, b, 8, 104, TEXT, &fonts::Font4);
        snprintf(b, sizeof(b), "%s  %+.1f dB to spare", verdict(margin, last->rssi), margin);
        text(g, b, 8, 132, color);

        const uint32_t ago = (now - last->at) / 1000;
        char tx[12] = "?";
        if (last->tx)
            name(last->tx, tx, sizeof(tx));
        if (last->hops == 0)
            snprintf(b, sizeof(b), "%lus ago, direct from %s", (unsigned long)ago, tx);
        else if (last->hops > 0)
            snprintf(b, sizeof(b), "%lus ago, relayed by %s", (unsigned long)ago, tx);
        else
            snprintf(b, sizeof(b), "%lus ago, sent by %s", (unsigned long)ago, tx);
        text(g, b, 8, 152, ago > 60 ? AMBER : DIM);
    } else {
        text(g, "--", 8, 48, DIM, &fonts::Font7);
        text(g, "listening...", 8, 104, TEXT, &fonts::Font4);
        text(g, _filter ? "nothing from this node in 2 min" : "nothing heard in the last 2 min", 8, 132, DIM);
        text(g, "keep walking, or pick a node and ping", 8, 152, DIM);
    }

    const int gx = 236, gy = 46, gw = 236, gh = 104;
    drawGraph(g, now, gx, gy, gw, gh);
    if (count)
        snprintf(b, sizeof(b), "lo %.1f  avg %.1f  hi %.1f  %d pkt", lo, sum / count, hi, count);
    else
        snprintf(b, sizeof(b), "no packets in 2 min");
    text(g, b, gx + gw, gy + gh + 12, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);

    // The last ping's answer
    const HuntPing &p = _log.lastPing();
    if (p.num && now - p.at < 10 * 60 * 1000) {
        NodeInfo info;
        char n[12], line[128];
        if (_nodes.find(p.num, info, false) && info.shortName[0])
            snprintf(n, sizeof(n), "%s", info.shortName);
        else
            snprintf(n, sizeof(n), "!%04x", (unsigned)(p.num & 0xFFFF));
        const unsigned long ago = (unsigned long)((now - p.at) / 1000);
        if (!p.hopsOut && !p.hopsBack && p.hasUp)
            snprintf(line, sizeof(line), "ping %s %lus ago: they hear you %.1f dB, you hear them %.1f dB", n, ago, p.up,
                     p.down);
        else if (!p.hopsOut && p.hasUp)
            snprintf(line, sizeof(line), "ping %s %lus ago: they hear you %.1f dB, reply took %u hops", n, ago, p.up,
                     (unsigned)p.hopsBack);
        else
            snprintf(line, sizeof(line), "ping %s %lus ago: out of direct range (%u hop%s out, %u back)", n, ago,
                     (unsigned)p.hopsOut, p.hopsOut == 1 ? "" : "s", (unsigned)p.hopsBack);
        fit(g, line, WIDTH - 16);
        text(g, line, 8, 180, p.hopsOut ? quality(1) : TEXT);
    }

    text(g, "wheel: node  enter: ping  m: mark  r: record  c: clear  bksp: back", 8, 204, ACCENT_DIM);
    _note.draw(g, now, 176);
}

} // namespace pagerui
#endif
