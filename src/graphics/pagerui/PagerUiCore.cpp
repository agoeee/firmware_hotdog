#if defined(PAGER_UI)
#include "PagerUiCore.h"
#include "Hotdog.h"
#include "PagerChat.h"
#include "PagerGps.h"
#include "PagerHunt.h"
#include "PagerMap.h"
#include "PagerNodes.h"
#include "PagerSettings.h"
#include "PagerTheme.h"
#include "PagerUiDraw.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr int CARDS = 6;
const char *const TITLES[CARDS] = {"MESSAGES", "NODES", "MAP", "GPS", "SIGNAL", "SETTINGS"};
const Screen TARGETS[CARDS] = {Screen::Messages, Screen::Nodes, Screen::Map, Screen::Gps, Screen::Hunt, Screen::Settings};

} // namespace

bool changedArea(const uint16_t *frame, uint16_t *shown, int width, int y, int rows, Area &out)
{
    int left = width, right = -1, top = -1, bottom = -1;
    for (int row = y; row < y + rows; row++) {
        const uint16_t *now = frame + (size_t)row * width;
        uint16_t *was = shown + (size_t)row * width;
        if (memcmp(now, was, width * sizeof(uint16_t)) == 0)
            continue;
        int a = 0, b = width - 1;
        while (now[a] == was[a])
            a++;
        while (now[b] == was[b])
            b--;
        memcpy(was + a, now + a, (b - a + 1) * sizeof(uint16_t));
        if (a < left)
            left = a;
        if (b > right)
            right = b;
        if (top < 0)
            top = row;
        bottom = row;
    }
    if (top < 0)
        return false;
    out = {left, top, right - left + 1, bottom - top + 1};
    return true;
}

void drawSplashBar(lgfx::LGFXBase &g, float progress)
{
    progress = progress < 0 ? 0 : progress > 1 ? 1 : progress;
    const int fill = (int)(SPLASH_BAR_W * progress);
    g.fillRoundRect(SPLASH_BAR_X, SPLASH_BAR_Y, SPLASH_BAR_W, SPLASH_BAR_H, 3, rgb(g, LINE));
    if (fill >= SPLASH_BAR_H)
        g.fillRoundRect(SPLASH_BAR_X, SPLASH_BAR_Y, fill, SPLASH_BAR_H, 3, rgb(g, ACCENT));
}

void drawSplash(lgfx::LGFXBase &g, const char *status, const char *version, float progress)
{
    g.fillScreen(rgb(g, BG));
    const int ground = 186;
    g.drawFastHLine(0, ground, WIDTH, rgb(g, ACCENT_DIM));
    for (int i = 0; i < 24; i++)
        g.drawPixel((i * 97 + 31) % WIDTH, 10 + (i * 53) % 60, rgb(g, DIM));
    drawMascot(g, 120, ground, 1000, false); // a moment with the eyes open

    g.setTextSize(1.5f);
    text(g, "MeshDog", 220, 40, ACCENT, &fonts::Font4);
    g.setTextSize(1);
    text(g, "a meshtastic pager", 222, 84, DIM);
    g.drawFastHLine(222, 106, 220, rgb(g, LINE));
    text(g, status, 222, 118, TEXT);
    if (progress >= 0)
        drawSplashBar(g, progress);
    text(g, version, WIDTH - 8, ground + 12, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
}

void App::lock()
{
    _screen = Screen::Lock;
    _slide = 0;
}

int signalBars(float margin, int rssi)
{
    int bars = margin >= 10 ? 4 : margin >= 5 ? 3 : margin >= 0 ? 2 : 1;
    if (rssi < -120 && bars > 2) // near the noise floor however clean the packet
        bars = 2;
    return bars;
}

void App::open(Screen s)
{
    _screen = s;
    if (s == Screen::Messages && chats)
        chats->open();
    else if (s == Screen::Messages)
        model.unread = 0;
    if (s == Screen::Settings && settings)
        settings->open();
    if (s == Screen::Nodes && nodes)
        nodes->open();
    if (s == Screen::Map && map)
        map->open();
    if (s == Screen::Hunt && hunt)
        hunt->open();
    if (s == Screen::Gps && gps)
        gps->open();
}

void App::input(Key k, char c)
{
    if (_screen == Screen::Settings && settings && k != Key::Button) {
        if (!settings->input(k, c, _now))
            goHome();
        return;
    }
    if (_screen == Screen::Nodes && nodes && k != Key::Button) {
        if (!nodes->input(k, c, _now))
            goHome();
        if (const uint32_t peer = nodes->takeChatRequest()) {
            if (chats) {
                open(Screen::Messages);
                chats->openConversation(Conversation{true, peer, 0});
            }
        }
        return;
    }
    if (_screen == Screen::Map && map && k != Key::Button) {
        if (!map->input(k, c, _now))
            goHome();
        if (const uint32_t num = map->takeNodeRequest()) {
            if (nodes) {
                open(Screen::Nodes);
                nodes->openNode(num);
            }
        }
        return;
    }
    if (_screen == Screen::Messages && chats && k != Key::Button) {
        if (!chats->input(k, c, _now))
            goHome();
        return;
    }
    if (_screen == Screen::Hunt && hunt && k != Key::Button) {
        if (!hunt->input(k, c, _now))
            goHome();
        return;
    }
    if (_screen == Screen::Gps && gps && k != Key::Button) {
        if (!gps->input(k, c, _now))
            goHome();
        return;
    }
    if (k == Key::DeleteWord)
        return; // only means something while typing
    if (k == Key::Cancel)
        k = Key::Back;
    if (k == Key::Button) {
        if (_screen == Screen::Lock)
            goHome();
        else
            lock();
        return;
    }
    if (_screen == Screen::Lock) {
        // Only a wheel press unlocks (Enter is the same event): keys get pressed in pockets.
        if (k == Key::Press)
            goHome();
        else if (k == Key::Char) {
            // Typing "wubb" toggles the Wubb theme; any other key just shows the unlock hint
            memmove(_typed, _typed + 1, sizeof(_typed) - 1);
            _typed[sizeof(_typed) - 1] = (char)tolower((unsigned char)c);
            if (memcmp(_typed, "wubb", 4) == 0) {
                memset(_typed, 0, sizeof(_typed));
                const bool on = themeId() != THEME_WUBB;
                _themeRequest = on ? THEME_WUBB : THEME_HOTDOG;
                setTheme(_themeRequest); // show it now; the firmware saves it
                _toast.say(on ? "the McDonald's unlocked" : "wubb off", _now);
            } else {
                _hint = true;
                _hintStart = _now;
            }
        } else {
            _hint = true;
            _hintStart = _now;
        }
        return;
    }
    if (_screen == Screen::Home) {
        if (k == Key::Next || k == Key::Prev) {
            const int d = k == Key::Next ? 1 : -1;
            _index = (_index + d + CARDS) % CARDS;
            _slide = -d;
        } else if (k == Key::Press) {
            open(TARGETS[_index]);
        } else if (k == Key::Back) {
            lock();
        } else if (k == Key::Char) {
            if (c == 'm')
                open(Screen::Messages);
            else if (c == 'n')
                open(Screen::Nodes);
            else if (c == 'g')
                open(Screen::Map);
            else if (c == 'h')
                open(Screen::Hunt);
            else if (c == 'p')
                open(Screen::Gps);
            else if (c == 's')
                open(Screen::Settings);
            else if (c == 'l')
                lock();
        }
        return;
    }
    if (k == Key::Back)
        goHome();
}

void App::tick(uint32_t nowMs)
{
    _now = nowMs;
    if (_hint && nowMs - _hintStart >= 2500) // elapsed time stays right when the clock wraps
        _hint = false;
    if (nowMs - _lastStep >= 30) {
        _lastStep = nowMs;
        _slide *= 0.65f;
        if (fabsf(_slide) < 0.02f)
            _slide = 0;
    }
}

bool App::animating() const
{
    return _screen == Screen::Lock || _slide != 0 || _toast.on ||
           (_screen == Screen::Settings && settings && settings->animating(_now)) ||
           (_screen == Screen::Nodes && nodes && nodes->animating(_now)) ||
           (_screen == Screen::Messages && chats && chats->animating(_now)) ||
           (_screen == Screen::Map && map && map->animating(_now)) ||
           (_screen == Screen::Hunt && hunt && hunt->animating(_now)) || (_screen == Screen::Gps && gps && gps->animating(_now));
}

void App::drawFrame(lgfx::LGFX_Sprite &g)
{
    draw(g);
    if (_progOn && _screen != Screen::Lock)
        drawProgress(g);
    _toast.draw(g, _now, _progOn && _screen != Screen::Lock ? 168 : 196); // above the bar while one shows
}

// A label and a percentage over a bar, in a panel along the bottom (where the screens keep their key hints)
void App::drawProgress(lgfx::LGFXBase &g)
{
    constexpr int X = 8, Y = 190, W = WIDTH - 16, H = 30;
    g.fillRoundRect(X, Y, W, H, 6, rgb(g, BG));
    g.drawRoundRect(X, Y, W, H, 6, rgb(g, LINE));
    text(g, _progLabel, X + 10, Y + 3, TEXT, &fonts::Font2);
    char right[48];
    if (_progPct >= 0)
        snprintf(right, sizeof(right), "%s%s%d%%", _progDetail, _progDetail[0] ? "   " : "", _progPct);
    else
        snprintf(right, sizeof(right), "%s", _progDetail[0] ? _progDetail : "starting...");
    text(g, right, X + W - 10, Y + 3, ACCENT, &fonts::Font2, lgfx::textdatum_t::top_right);
    const int bx = X + 10, by = Y + H - 9, bw = W - 20;
    g.fillRoundRect(bx, by, bw, 5, 2, rgb(g, LINE));
    if (_progPct > 0)
        g.fillRoundRect(bx, by, bw * _progPct / 100 < 5 ? 5 : bw * _progPct / 100, 5, 2, rgb(g, ACCENT));
}

void App::draw(lgfx::LGFXBase &g)
{
    g.fillScreen(rgb(g, BG));
    if (_screen == Screen::Lock)
        drawLock(g);
    else if (_screen == Screen::Home)
        drawHome(g);
    else
        drawPage(g);
    drawStatus(g, _screen != Screen::Lock);
    if (model.pairingPin[0])
        drawPairing(g);
}

void App::drawStatus(lgfx::LGFXBase &g, bool withClock)
{
    g.fillRect(0, 0, WIDTH, 17, rgb(g, PANEL));
    g.drawFastHLine(0, 17, WIDTH, rgb(g, LINE));
    // Short enough that the name and the unread badge stay clear of the clock
    char name[sizeof(model.name)];
    ascii(model.name, name, sizeof(name));
    g.setFont(&fonts::Font2);
    for (size_t len = strlen(name); len && g.textWidth(name) > 140; len--)
        name[len - 1] = 0;
    text(g, name, 6, 1, ACCENT);
    if (model.unread && _screen != Screen::Lock) {
        char b[16];
        snprintf(b, sizeof(b), "%u new", (unsigned)model.unread);
        g.setFont(&fonts::Font2);
        const int x = 12 + g.textWidth(name);
        const int w = g.textWidth(b) + 10;
        g.fillRoundRect(x, 1, w, 15, 6, rgb(g, AMBER));
        text(g, b, x + 5, 1, BG);
    }
    if (withClock)
        text(g, model.clock, WIDTH / 2, 1, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);

    char batt[16] = "--%";
    if (model.battery >= 0)
        snprintf(batt, sizeof(batt), "%s%d%%", model.charging ? "+" : "", model.battery);
    const bool low = model.battery >= 0 && model.battery <= 15 && !model.charging;
    text(g, batt, WIDTH - 6, 1, low ? AMBER : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    text(g, "BT", WIDTH - 52, 1, model.btConnected ? ACCENT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    text(g, "GPS", WIDTH - 76, 1, model.gpsFix ? ACCENT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    text(g, "WiFi", WIDTH - 106, 1, model.wifiConnected ? ACCENT : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    // Signal: how well the radio hears the mesh
    const int sx = WIDTH - 160;
    for (int i = 0; i < 4; i++) {
        const int h = 4 + i * 3;
        const bool on = model.signal > i;
        const uint32_t color = !on ? LINE : model.signal == 1 ? AMBER : ACCENT;
        g.fillRect(sx + i * 5, 14 - h, 3, h, rgb(g, color));
    }
}

void App::drawLock(lgfx::LGFXBase &g)
{
    const int ground = 170;
    // Daytime from 6 am to 6 pm: a lighter sky, the sun and two clouds; otherwise the moon and stars
    if (model.hour >= 6 && model.hour < 18) {
        const Theme &th = theme();
        g.fillRect(0, 18, WIDTH, ground - 18, rgb(g, th.daySky));
        for (int i = 0; i < 8; i++) {
            const float a = i * 0.785398f;
            g.drawWideLine(404 + cosf(a) * 20, 46 + sinf(a) * 20, 404 + cosf(a) * 27, 46 + sinf(a) * 27, 1.5f,
                           rgb(g, ACCENT));
        }
        g.fillCircle(404, 46, 15, rgb(g, ACCENT));
        const int drift = (int)((_now / 400) % (WIDTH + 120)); // clouds move slowly across
        for (int c = 0; c < 2; c++) {
            const int cx = (drift + c * 260) % (WIDTH + 120) - 60, cy = 40 + c * 22;
            g.fillRoundRect(cx, cy, 56, 14, 7, rgb(g, th.cloud));
            g.fillCircle(cx + 20, cy + 2, 10, rgb(g, th.cloud));
            g.fillCircle(cx + 34, cy + 1, 8, rgb(g, th.cloud));
        }
    } else {
        g.fillCircle(404, 46, 15, rgb(g, TEXT));
        g.fillCircle(398, 42, 13, rgb(g, BG));
        for (int i = 0; i < 24; i++)
            g.drawPixel((i * 97 + 31) % WIDTH, 22 + (i * 53) % 70, rgb(g, DIM));
    }
    const int hx[] = {-20, 90, 160, 240, 330, 400, 500};
    const int hy[] = {170, 92, 134, 76, 142, 108, 160};
    for (int i = 0; i < 6; i++) {
        g.fillTriangle(hx[i], hy[i], hx[i + 1], hy[i + 1], hx[i], ground, rgb(g, PANEL));
        g.fillTriangle(hx[i + 1], hy[i + 1], hx[i + 1], ground, hx[i], ground, rgb(g, PANEL));
        g.drawLine(hx[i], hy[i], hx[i + 1], hy[i + 1], rgb(g, ACCENT_DIM));
    }
    g.drawFastHLine(0, ground, WIDTH, rgb(g, ACCENT_DIM));
    for (int i = 0; i < 9; i++) {
        const int x = WIDTH - (int)((_now / 18 + i * 60) % (WIDTH + 40));
        g.drawFastHLine(x, ground - 2, 12, rgb(g, ACCENT_DIM));
    }

    const bool excited = model.unread > 0;
    drawMascot(g, MASCOT_X, MASCOT_GROUND, _now, excited);

    const char *say = nullptr;
    const Theme &th = theme();
    if (excited)
        say = th.excited;
    else if (model.battery >= 0 && model.battery <= 15 && !model.charging)
        say = th.cold;
    else if ((_now / 4000) % 3 == 0)
        say = th.quips[(_now / 12000) % th.quipCount];
    if (say) {
        g.setFont(&fonts::Font2);
        const int w = g.textWidth(say) + 16;
        g.fillRoundRect(296, 74, w, 24, 8, rgb(g, TEXT));
        g.fillTriangle(304, 96, 318, 96, 290, 108, rgb(g, TEXT));
        text(g, say, 304, 78, BG);
    }

    g.fillRect(0, ground + 2, WIDTH, HEIGHT - ground - 2, rgb(g, BG));
    text(g, model.clock, 8, 176, ACCENT, &fonts::Font4);
    if (model.unread) {
        char b[32];
        snprintf(b, sizeof(b), "%u unread message%s", (unsigned)model.unread, model.unread == 1 ? "" : "s");
        text(g, b, 140, 182, AMBER);
    } else if (model.regionUnset) {
        text(g, "set LoRa region in the app", 140, 182, AMBER);
    }
    text(g, model.date, WIDTH - 8, 182, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    char line[48];
    batteryLine(line, sizeof(line));
    text(g, _hint ? "// press the wheel to unlock" : line, 8, 204, ACCENT_DIM);
}

namespace
{
void duration(uint16_t minutes, char *buf, size_t n)
{
    if (minutes >= 60)
        snprintf(buf, n, "%u h %u min", (unsigned)(minutes / 60), (unsigned)(minutes % 60));
    else
        snprintf(buf, n, "%u min", (unsigned)minutes);
}
} // namespace

// The lock screen's bottom line: charging state on a charger, the time left on battery
void App::batteryLine(char *buf, size_t n) const
{
    char d[20];
    const bool knownFull = model.minutesToFull != 0xFFFF && model.minutesToFull > 0;
    const bool knownLeft = model.minutesLeft != 0xFFFF && model.minutesLeft > 0;
    if (model.charging && model.battery >= 0 && knownFull) {
        duration(model.minutesToFull, d, sizeof(d));
        snprintf(buf, n, "// charging %d%%, full in %s", model.battery, d);
    } else if (model.charging && model.battery >= 0) {
        snprintf(buf, n, "// charging %d%%", model.battery);
    } else if (model.usb && model.battery >= 95) {
        snprintf(buf, n, "// charged");
    } else if (!model.usb && knownLeft) {
        duration(model.minutesLeft, d, sizeof(d));
        snprintf(buf, n, "// about %s left", d);
    } else {
        snprintf(buf, n, "// meshdog");
    }
}

void App::drawCard(lgfx::LGFXBase &g, int k)
{
    const float pos = k + _slide * -1.0f;
    const float away = fminf(fabsf(pos), 2.0f);
    const int cx = (int)lroundf(WIDTH / 2 + pos * 164);
    const int w = (int)lroundf(150 - fminf(away, 1.0f) * 38);
    const int h = (int)lroundf(118 - fminf(away, 1.0f) * 26);
    const int idx = ((_index + k) % CARDS + CARDS) % CARDS;
    const bool focus = k == 0 && fabsf(_slide) < 0.25f;
    const int x = cx - w / 2, y = 101 - h / 2;

    g.fillRect(x, y, w, h, rgb(g, focus ? PANEL : BG));
    g.drawRect(x, y, w, h, rgb(g, focus ? ACCENT : LINE));
    if (focus)
        g.drawRect(x - 2, y - 2, w + 4, h + 4, rgb(g, ACCENT_DIM));
    text(g, TITLES[idx], cx, y + 12, focus ? ACCENT : DIM, focus ? &fonts::Font4 : &fonts::Font2, lgfx::textdatum_t::top_center);
    if (!focus)
        return;
    char sub[32];
    if (TARGETS[idx] == Screen::Messages) {
        if (model.unread)
            snprintf(sub, sizeof(sub), "%u unread", (unsigned)model.unread);
        else
            snprintf(sub, sizeof(sub), "up to date");
    } else if (TARGETS[idx] == Screen::Nodes) {
        snprintf(sub, sizeof(sub), "%u known", (unsigned)model.nodesTotal);
    } else if (TARGETS[idx] == Screen::Map) {
        snprintf(sub, sizeof(sub), "who is where");
    } else if (TARGETS[idx] == Screen::Hunt) {
        snprintf(sub, sizeof(sub), "find dead zones");
    } else if (TARGETS[idx] == Screen::Gps) {
        snprintf(sub, sizeof(sub), model.gpsFix ? "fix" : "no fix");
    } else {
        snprintf(sub, sizeof(sub), "all settings");
    }
    text(g, sub, cx, y + h - 22, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);
}

void App::drawHome(lgfx::LGFXBase &g)
{
    drawCard(g, -1);
    drawCard(g, 1);
    drawCard(g, 0);
    char foot[96];
    snprintf(foot, sizeof(foot), "%s  //  %s  //  %u of %u nodes online", model.shortName, model.channel,
             (unsigned)model.nodesOnline, (unsigned)model.nodesTotal);
    text(g, foot, WIDTH / 2, 198, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
}

void App::drawPage(lgfx::LGFXBase &g)
{
    if (_screen == Screen::Settings && settings) {
        settings->draw(g, _now);
        return;
    }
    if (_screen == Screen::Nodes && nodes) {
        nodes->draw(g, _now);
        return;
    }
    if (_screen == Screen::Messages && chats) {
        chats->draw(g, _now);
        return;
    }
    if (_screen == Screen::Map && map) {
        map->draw(g, _now);
        return;
    }
    if (_screen == Screen::Hunt && hunt) {
        hunt->draw(g, _now);
        return;
    }
    if (_screen == Screen::Gps && gps) {
        gps->draw(g, _now);
        return;
    }
    // A screen whose component the firmware did not provide
    text(g, "not available", WIDTH / 2, 100, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
}

void App::drawPairing(lgfx::LGFXBase &g)
{
    g.fillRoundRect(110, 50, 260, 122, 8, rgb(g, PANEL));
    g.drawRoundRect(110, 50, 260, 122, 8, rgb(g, ACCENT));
    text(g, "Bluetooth pairing PIN", WIDTH / 2, 64, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);
    text(g, model.pairingPin, WIDTH / 2, 98, ACCENT, &fonts::Font4, lgfx::textdatum_t::top_center);
    text(g, "enter this on your phone", WIDTH / 2, 142, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
}

} // namespace pagerui
#endif
