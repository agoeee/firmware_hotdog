#if defined(PAGER_UI)
#include "PagerGps.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace pagerui
{

void coordinate(int32_t v, bool lat, char *buf, size_t n)
{
    const char hemi = lat ? (v < 0 ? 'S' : 'N') : (v < 0 ? 'W' : 'E');
    const long a = labs((long)v);
    snprintf(buf, n, "%ld.%05ld %c", a / 10000000L, (a % 10000000L) / 100L, hemi);
}

const char *compassPoint(float degrees)
{
    static const char *const P[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int i = (int)((degrees + 22.5f) / 45.0f);
    return P[((i % 8) + 8) % 8];
}

bool Gps::input(Key k, char c, uint32_t now)
{
    (void)c;
    if (k == Key::Back || k == Key::Cancel)
        return false;
    if (k == Key::Press) {
        char note[64];
        _backend.sendPosition(note, sizeof(note));
        _note.say(note, now);
    }
    return true;
}

void Gps::draw(lgfx::LGFXBase &g, uint32_t now)
{
    GpsInfo i;
    _backend.read(i);
    text(g, "GPS", 8, 22, ACCENT);
    const char *state = !i.present && !i.fixed  ? "no receiver found"
                        : i.fixed               ? "fixed position"
                        : !i.enabled            ? "off"
                        : !i.fix                ? "searching..."
                        : i.fixType == 2        ? "2D fix"
                                                : "3D fix";
    text(g, state, WIDTH - 8, 22, i.fix || i.fixed ? ACCENT : AMBER, &fonts::Font2, lgfx::textdatum_t::top_right);
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));

    if (!i.enabled && !i.fixed) {
        text(g, i.present ? "GPS is off" : "no GPS receiver answered", WIDTH / 2, 80, TEXT, body(),
             lgfx::textdatum_t::top_center);
        text(g, "turn it on in Settings > Position > GPS", WIDTH / 2, 112, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    } else {
        // Where we are, large
        char la[24], lo[24];
        const bool have = i.fix || i.fixed || i.lat || i.lon;
        if (have) {
            coordinate(i.lat, true, la, sizeof(la));
            coordinate(i.lon, false, lo, sizeof(lo));
        } else {
            snprintf(la, sizeof(la), "--.----- -");
            snprintf(lo, sizeof(lo), "---.----- -");
        }
        text(g, la, 12, 50, have ? TEXT : DIM, &fonts::Font4);
        text(g, lo, 12, 78, have ? TEXT : DIM, &fonts::Font4);

        // Satellites as bars: how many the receiver uses
        const int bx = 300, by = 52;
        text(g, "satellites", bx, by, DIM);
        for (int s = 0; s < 12; s++) {
            const int x = bx + s * 14, h = 6 + s * 2;
            g.fillRect(x, by + 46 - h, 10, h, rgb(g, s < i.satellites ? ACCENT : LINE));
        }
        char sats[24];
        snprintf(sats, sizeof(sats), "%u in use", (unsigned)i.satellites);
        text(g, sats, WIDTH - 12, by, i.satellites ? TEXT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);

        // Figures: altitude, speed and heading, accuracy, age of the fix
        const bool imp = _backend.imperial();
        char alt[32], spd[32], acc[32], age[32];
        if (imp)
            snprintf(alt, sizeof(alt), "%ld ft", (long)lroundf(i.alt * 3.28084f));
        else
            snprintf(alt, sizeof(alt), "%ld m", (long)i.alt);
        const float deg = i.track / 100000.0f;
        if (i.speedKmh < 2)
            snprintf(spd, sizeof(spd), "still");
        else if (imp)
            snprintf(spd, sizeof(spd), "%ld mph %s", (long)lroundf(i.speedKmh * 0.621371f), compassPoint(deg));
        else
            snprintf(spd, sizeof(spd), "%lu km/h %s", (unsigned long)i.speedKmh, compassPoint(deg));
        if (i.hdop && i.fix) // a rough horizontal error: HDOP times a typical 2.5 m for a modern receiver
            snprintf(acc, sizeof(acc), "about %ld %s", (long)lroundf(i.hdop / 100.0f * (imp ? 8.2f : 2.5f)), imp ? "ft" : "m");
        else
            snprintf(acc, sizeof(acc), "-");
        if (i.fixed)
            snprintf(age, sizeof(age), "set by hand");
        else if (!i.fixAgeMs)
            snprintf(age, sizeof(age), "no fix yet");
        else if (i.fixAgeMs < 2000)
            snprintf(age, sizeof(age), "now");
        else
            snprintf(age, sizeof(age), "%lu s ago", (unsigned long)(i.fixAgeMs / 1000));
        const char *labels[] = {"Altitude", "Moving", "Accuracy", "Last fix"};
        const char *values[] = {alt, spd, acc, age};
        for (int r = 0; r < 4; r++) {
            const int y = 112 + r * 18;
            text(g, labels[r], 12, y, DIM);
            text(g, values[r], 200, y, TEXT);
        }
    }
    text(g, "press: send my position   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2,
         lgfx::textdatum_t::top_center);
    _note.draw(g, now, 170);
}

} // namespace pagerui
#endif
