#if defined(PAGER_UI)
#include "PagerUiCore.h"
#include "Hotdog.h"
#include "PagerChat.h"
#include "PagerMap.h"
#include "PagerNodes.h"
#include "PagerSettings.h"
#include "PagerUiDraw.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr int CARDS = 4;
const char *const TITLES[CARDS] = {"MESSAGES", "NODES", "MAP", "SETTINGS"};
const Screen TARGETS[CARDS] = {Screen::Messages, Screen::Nodes, Screen::Map, Screen::Settings};

// Word-wraps into at most maxLines lines.
void wrapped(lgfx::LGFXBase &g, const char *s, int x, int y, int w, int maxLines, uint32_t color)
{
    char clean[240];
    ascii(s, clean, sizeof(clean));
    const size_t n = strlen(clean);
    g.setFont(&fonts::Font2);
    size_t start = 0;
    for (int line = 0; line < maxLines && start < n; line++) {
        char buf[240];
        size_t len = 0, lastSpace = 0;
        while (start + len < n) {
            buf[len] = clean[start + len];
            buf[len + 1] = 0;
            if (g.textWidth(buf) > w)
                break;
            if (buf[len] == ' ')
                lastSpace = len;
            len++;
        }
        if (start + len < n && lastSpace)
            len = lastSpace + 1;
        if (!len)
            break;
        memcpy(buf, clean + start, len);
        buf[len] = 0;
        text(g, buf, x, y + line * 18, color);
        start += len;
    }
}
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

void drawSplash(lgfx::LGFXBase &g, const char *status, const char *version)
{
    g.fillScreen(rgb(g, BG));
    const int ground = 186;
    g.drawFastHLine(0, ground, WIDTH, rgb(g, ACCENT_DIM));
    for (int i = 0; i < 24; i++)
        g.drawPixel((i * 97 + 31) % WIDTH, 10 + (i * 53) % 60, rgb(g, DIM));
    drawHotdog(g, 120, ground, 1000, false); // a moment with the eyes open

    g.setTextSize(1.5f);
    text(g, "MeshDog", 220, 40, ACCENT, &fonts::Font4);
    g.setTextSize(1);
    text(g, "a meshtastic pager", 222, 84, DIM);
    g.drawFastHLine(222, 106, 220, rgb(g, LINE));
    text(g, status, 222, 118, TEXT);
    text(g, version, WIDTH - 8, ground + 12, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
}

void App::lock()
{
    _screen = Screen::Lock;
    _slide = 0;
    _pending = _trans = Trans::None;
}

int signalBars(float margin, int rssi)
{
    int bars = margin >= 10 ? 4 : margin >= 5 ? 3 : margin >= 0 ? 2 : 1;
    if (rssi < -120 && bars > 2) // near the noise floor however clean the packet
        bars = 2;
    return bars;
}

void App::goLock()
{
    lock();
    begin(Trans::Lock);
}

void App::goHome(Trans t)
{
    begin(t);
    _screen = Screen::Home;
}

void App::open(Screen s)
{
    begin(Trans::Forward);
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
}

void App::input(Key k, char c)
{
    if (_screen == Screen::Settings && settings && k != Key::Button) {
        const int depth = settings->depth();
        if (!settings->input(k, c, _now))
            goHome(Trans::Back);
        else if (settings->depth() != depth)
            begin(settings->depth() > depth ? Trans::Forward : Trans::Back);
        return;
    }
    if (_screen == Screen::Nodes && nodes && k != Key::Button) {
        const int depth = nodes->depth();
        if (!nodes->input(k, c, _now))
            goHome(Trans::Back);
        else if (nodes->depth() != depth)
            begin(nodes->depth() > depth ? Trans::Forward : Trans::Back);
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
            goHome(Trans::Back);
        if (const uint32_t num = map->takeNodeRequest()) {
            if (nodes) {
                open(Screen::Nodes);
                nodes->openNode(num);
            }
        }
        return;
    }
    if (_screen == Screen::Messages && chats && k != Key::Button) {
        const int depth = chats->depth();
        if (!chats->input(k, c, _now))
            goHome(Trans::Back);
        else if (chats->depth() != depth)
            begin(chats->depth() > depth ? Trans::Forward : Trans::Back);
        return;
    }
    if (k == Key::Cancel)
        k = Key::Back;
    if (k == Key::Button) {
        if (_screen == Screen::Lock)
            goHome(Trans::Unlock);
        else
            goLock();
        return;
    }
    if (_screen == Screen::Lock) {
        // Only a wheel press unlocks (Enter is the same event): keys get pressed in pockets.
        if (k == Key::Press)
            goHome(Trans::Unlock);
        else {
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
            goLock();
        } else if (k == Key::Char) {
            if (c == 'm')
                open(Screen::Messages);
            else if (c == 'n')
                open(Screen::Nodes);
            else if (c == 'g')
                open(Screen::Map);
            else if (c == 's')
                open(Screen::Settings);
            else if (c == 'l')
                goLock();
        }
        return;
    }
    if (k == Key::Back)
        goHome(Trans::Back);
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
    return _screen == Screen::Lock || _slide != 0 || _trans != Trans::None || _pending != Trans::None ||
           (_screen == Screen::Settings && settings && settings->animating(_now)) ||
           (_screen == Screen::Nodes && nodes && nodes->animating(_now)) ||
           (_screen == Screen::Messages && chats && chats->animating(_now)) ||
           (_screen == Screen::Map && map && map->animating(_now));
}

void App::drawFrame(lgfx::LGFX_Sprite &g)
{
    uint16_t *buf = (uint16_t *)g.getBuffer();
    const size_t bytes = (size_t)WIDTH * HEIGHT * sizeof(uint16_t);
    const bool can = buf && _from && _to && g.width() == WIDTH && g.height() == HEIGHT;
    if (_pending != Trans::None && can) {
        if (_pending == Trans::Unlock) {
            // Start from the lock screen without its hot dog: the animation runs it off and back
            const Screen s = _screen;
            _screen = Screen::Lock;
            _hideMascot = true;
            draw(g);
            _screen = s;
            _hideMascot = false;
        }
        memcpy(_from, buf, bytes); // what is on screen now is where the change starts
        _trans = _pending;
        _transStart = _now;
        _transFrame = 0;
        // The new screen, drawn once: each frame of the animation only blends the two pictures
        _hideMascot = _trans == Trans::Lock; // it lands where the lock screen's hot dog stands
        draw(g);
        _hideMascot = false;
        memcpy(_to, buf, bytes);
    }
    _pending = Trans::None;
    if (_trans != Trans::None) {
        const uint32_t elapsed = _now - _transStart;
        const uint32_t total = transitionMs(_trans);
        if (can && elapsed < total) {
            composeTransition(_trans, g, _from, _to, (float)elapsed / total, elapsed, _transFrame++);
            return;
        }
        _trans = Trans::None; // finished: from here on the plain screen
    }
    draw(g);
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
    // Signal: how well the radio hears the mesh
    const int sx = WIDTH - 126;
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
    // moon and hills
    g.fillCircle(404, 46, 15, rgb(g, TEXT));
    g.fillCircle(398, 42, 13, rgb(g, BG));
    for (int i = 0; i < 24; i++)
        g.drawPixel((i * 97 + 31) % WIDTH, 22 + (i * 53) % 70, rgb(g, DIM));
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
    if (!_hideMascot) // the screen-change animation is drawing it instead
        drawHotdog(g, MASCOT_X, MASCOT_GROUND, _now, excited);

    const char *say = nullptr;
    static const char *const QUIPS[] = {"relish the signal", "i'm on a roll", "mustard the courage", "frankly, all clear",
                                        "ketchup with me later"};
    if (excited)
        say = "hot off the mesh!";
    else if (model.battery >= 0 && model.battery <= 15 && !model.charging)
        say = "i'm running cold...";
    else if ((_now / 4000) % 3 == 0)
        say = QUIPS[(_now / 12000) % 5];
    if (say && !_hideMascot) {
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
    text(g, _hint ? "// press the wheel to unlock" : "// meshdog", 8, 204, ACCENT_DIM);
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
    const char *title = _screen == Screen::Messages ? "MESSAGES"
                        : _screen == Screen::Nodes  ? "NODES"
                        : _screen == Screen::Map    ? "MAP"
                                                    : "SETTINGS";
    text(g, title, 8, 22, ACCENT);
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    char b[96];
    if (_screen == Screen::Messages) {
        if (model.lastText[0]) {
            snprintf(b, sizeof(b), "latest, from %s", model.lastFrom);
            text(g, b, 8, 52, DIM);
            wrapped(g, model.lastText, 8, 74, WIDTH - 16, 4, TEXT);
        } else {
            text(g, "no messages since power on", 8, 52, TEXT);
        }
        text(g, "reply from the phone app for now: chats come next", 8, 182, ACCENT_DIM);
    } else if (_screen == Screen::Nodes) {
        snprintf(b, sizeof(b), "%u nodes known, %u online", (unsigned)model.nodesTotal, (unsigned)model.nodesOnline);
        text(g, b, 8, 52, TEXT);
        text(g, "the node list comes in a later step", 8, 182, ACCENT_DIM);
    } else {
        snprintf(b, sizeof(b), "name     %s (%s)", model.name, model.shortName);
        text(g, b, 8, 52, TEXT);
        snprintf(b, sizeof(b), "channel  %s", model.channel);
        text(g, b, 8, 72, TEXT);
        text(g, model.regionUnset ? "region   NOT SET" : "region   set", 8, 92, model.regionUnset ? AMBER : TEXT);
        text(g, "change settings from the phone app for now", 8, 182, ACCENT_DIM);
    }
    text(g, "backspace: back", WIDTH / 2, 204, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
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
