// Signal Hunt: live SNR and RSSI of packets the radio hears, for walking around to find dead zones.
// Builds on a PC as well as the device (no Arduino or firmware calls).
#pragma once
#include "PagerNodes.h"
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include <stdint.h>

namespace pagerui
{

// One packet heard over our radio. SNR and RSSI are of the node that transmitted it: the sender when it
// came direct, otherwise the last relay.
struct HuntSample {
    uint32_t at = 0;   // millis when heard
    uint32_t from = 0; // the sender
    float snr = 0;
    int16_t rssi = 0;
    int8_t hops = -1; // hops it travelled, -1 unknown
    uint8_t tx = 0;   // low byte of the transmitting node's number, 0 unknown
};

// A traceroute answer to a ping: how well each end heard the other on the last hop.
struct HuntPing {
    uint32_t num = 0, at = 0;
    float up = 0, down = 0; // up: their SNR hearing the hop before them; down: ours hearing the hop before us
    bool hasUp = false;
    uint8_t hopsOut = 0, hopsBack = 0;
};

// Recent samples, filled by the firmware whatever screen shows, read by the Hunt screen.
class HuntLog
{
  public:
    static constexpr int MAX = 160;
    float floor = -17.5f; // decode limit for the spreading factor in use, dB
    // Coverage logging: while on, the firmware writes each packet with our GPS position to the SD card
    bool recording = false;
    uint32_t logged = 0;      // rows written since recording started
    bool waitingForFix = false; // the last packet came without a position to log it at
    bool cardMissing = false;   // recording stopped because the card went away
    bool (*cardReady)() = nullptr; // set by the firmware: recording only starts with a card in

    void add(const HuntSample &s)
    {
        _s[_next] = s;
        _next = (_next + 1) % MAX;
        if (_count < MAX)
            _count++;
        _version++;
    }
    void ping(const HuntPing &p)
    {
        _ping = p;
        _version++;
    }
    void clear()
    {
        _count = 0;
        _ping = HuntPing();
        _version++;
    }
    int count() const { return _count; }
    const HuntSample &get(int i) const { return _s[(_next - 1 - i + MAX) % MAX]; } // 0 is the newest
    const HuntPing &lastPing() const { return _ping; }
    uint32_t version() const { return _version; }

  private:
    HuntSample _s[MAX];
    int _next = 0, _count = 0;
    HuntPing _ping;
    uint32_t _version = 0;
};

class Hunt
{
  public:
    static constexpr uint32_t WINDOW_MS = 120000; // the graph and the figures under it
    static constexpr int MARKS = 8;

    Hunt(HuntLog &log, NodesBackend &nodes) : _log(log), _nodes(nodes) {}

    void open() { _filter = 0; }
    bool input(Key k, char c, uint32_t now); // false: leave the screen
    void draw(lgfx::LGFXBase &g, uint32_t now);
    bool animating(uint32_t now) const { return _note.active(now); }

    // For tests
    uint8_t filter() const { return _filter; }
    int marks() const { return _marks; }

  private:
    bool matches(const HuntSample &s) const { return !_filter || s.tx == _filter; }
    int heardNodes(uint8_t *out, int max) const;           // transmitters heard recently, newest first
    uint32_t resolve(uint8_t tx) const;                    // a node number for a transmitter's low byte, 0 if unsure
    void name(uint8_t tx, char *out, size_t n) const;      // its short name, or "..3f"
    void drawGraph(lgfx::LGFXBase &g, uint32_t now, int x, int y, int w, int h);

    HuntLog &_log;
    NodesBackend &_nodes;
    uint8_t _filter = 0; // only this transmitter, 0 for all
    // resolve() scans the node list; the screen asks twice a frame, so answers are kept until a packet arrives
    mutable struct {
        uint8_t tx;
        uint32_t num, version;
    } _known[2] = {};
    uint32_t _mark[MARKS] = {};
    int _marks = 0;
    Notice _note;
};

} // namespace pagerui
