// Screens and navigation for the T-LoRa Pager UI. No Meshtastic or Arduino dependencies, so it also builds on a PC.
#pragma once
#include "PagerTransitions.h"
#include "PagerUiDraw.h"
#include <LovyanGFX.hpp>
#include <stdint.h>

namespace pagerui
{

constexpr int WIDTH = 480;
constexpr int HEIGHT = 222;
constexpr int MASCOT_X = 240, MASCOT_GROUND = 170; // where the hot dog stands on the lock screen

// Bars (1-4) from the average link margin (SNR above the decode limit, dB) and RSSI (dBm).
int signalBars(float margin, int rssi);

// What the screens show; filled in by the firmware side.
struct Model {
    char name[40] = "MeshDog";
    char shortName[8] = "";
    char channel[20] = "";
    char clock[8] = "--:--";
    char date[20] = "";
    char pairingPin[8] = ""; // non-empty while a phone is pairing
    int battery = -1;        // percent, -1 unknown
    int signal = -1;         // bars 1-4, -1 nothing heard lately
    bool charging = false;
    bool gpsFix = false;
    bool btConnected = false;
    bool wifiConnected = false;
    bool regionUnset = false;
    uint16_t unread = 0;
    uint16_t nodesOnline = 0;
    uint16_t nodesTotal = 0;
};

enum class Key : uint8_t { Next, Prev, Press, Back, Char, Button, Cancel, DeleteWord }; // DeleteWord: Backspace held
class Settings;
class Nodes;
class Chats;
class MapView;

enum class Screen : uint8_t { Lock, Home, Messages, Nodes, Map, Settings };

// A rectangle of the screen that needs sending to the panel.
struct Area {
    int x, y, w, h;
};

// Compares rows [y, y + rows) of a 16-bit frame with what the panel last got. Returns false if nothing
// changed; otherwise sets out to the smallest rectangle holding the changes and records them in shown.
bool changedArea(const uint16_t *frame, uint16_t *shown, int width, int y, int rows, Area &out);

// Shown while the firmware starts, before the App runs.
void drawSplash(lgfx::LGFXBase &g, const char *status, const char *version);

class App
{
  public:
    Model model;
    Settings *settings = nullptr; // the settings screens, when the firmware provides them
    Nodes *nodes = nullptr;       // the node list and details
    Chats *chats = nullptr;       // conversations
    MapView *map = nullptr;       // node positions

    void input(Key k, char c = 0);
    void tick(uint32_t nowMs);
    void draw(lgfx::LGFXBase &g);
    // Draws the current screen, animating the change from the last frame when the screen changed.
    // from and to are spare frame buffers of the sprite's size; without them changes are instant.
    void drawFrame(lgfx::LGFX_Sprite &g);
    void setFrameBuffers(uint16_t *from, uint16_t *to)
    {
        _from = from;
        _to = to;
    }
    void lock(); // straight to the lock screen, no animation (the screen is going dark)

    Screen screen() const { return _screen; }
    int selected() const { return _index; }
    bool animating() const;
    // A short message over whatever screen is showing, e.g. what a button shortcut did
    void say(const char *msg, uint32_t now) { _toast.say(msg, now); }
    bool transitioning() const { return _trans != Trans::None || _pending != Trans::None; }

  private:
    void open(Screen s);
    void goLock();
    void goHome(Trans t);
    void begin(Trans t) { _pending = _from && _to ? t : Trans::None; }
    void drawStatus(lgfx::LGFXBase &g, bool withClock);
    void drawLock(lgfx::LGFXBase &g);
    void drawHome(lgfx::LGFXBase &g);
    void drawCard(lgfx::LGFXBase &g, int k);
    void drawPage(lgfx::LGFXBase &g);
    void drawPairing(lgfx::LGFXBase &g);

    Screen _screen = Screen::Lock;
    int _index = 0;
    float _slide = 0;
    uint32_t _now = 0;
    uint32_t _lastStep = 0;
    uint32_t _hintStart = 0;
    Trans _pending = Trans::None, _trans = Trans::None;
    bool _hideMascot = false;
    Notice _toast;
    uint32_t _transStart = 0, _transFrame = 0;
    uint16_t *_from = nullptr, *_to = nullptr;
    bool _hint = false;
};

} // namespace pagerui
