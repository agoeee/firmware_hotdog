// The GPS screen: fix, satellites, where we are, how fast and which way, and sending our position.
// Builds on a PC as well as the device (no Arduino or firmware calls).
#pragma once
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{

struct GpsInfo {
    bool present = false; // a receiver answered at start
    bool enabled = false; // GPS mode is on
    bool fixed = false;   // a fixed position is set instead
    bool fix = false;
    uint8_t fixType = 0; // 2 = 2D, 3 = 3D
    uint8_t satellites = 0;
    uint32_t hdop = 0;                 // x100
    int32_t lat = 0, lon = 0, alt = 0; // 1e-7 degrees, metres
    uint32_t speedKmh = 0;
    uint32_t track = 0;    // 1e-5 degrees
    uint32_t fixAgeMs = 0; // since the last fix; 0 never
};

class GpsBackend
{
  public:
    virtual ~GpsBackend() = default;
    virtual void read(GpsInfo &out) = 0;
    virtual bool imperial() = 0;
    // Broadcasts our position now; note says what happened.
    virtual void sendPosition(char *note, size_t n) = 0;
};

class Gps
{
  public:
    explicit Gps(GpsBackend &backend) : _backend(backend) {}
    void open() {}
    bool input(Key k, char c, uint32_t now); // false: leave the screen
    void draw(lgfx::LGFXBase &g, uint32_t now);
    bool animating(uint32_t now) const { return _note.active(now); }
    const char *notice() const { return _note.text; } // for tests

  private:
    GpsBackend &_backend;
    Notice _note;
};

// "45.51230 N" from 1e-7 degrees
void coordinate(int32_t v, bool lat, char *buf, size_t n);
// "NE" for a bearing in degrees
const char *compassPoint(float degrees);

} // namespace pagerui
