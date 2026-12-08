// Screens and navigation for the T-LoRa Pager UI. No Meshtastic or Arduino dependencies, so it also builds on a PC.
#pragma once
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
    int8_t hour = -1;        // local hour 0-23, -1 if the time is unknown (shows night)
    bool charging = false;
    bool usb = false;                 // on a charger or a computer
    uint16_t minutesLeft = 0xFFFF;    // on battery, from the fuel gauge; 0xFFFF unknown
    uint16_t minutesToFull = 0xFFFF;  // while charging; 0xFFFF unknown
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
class Hunt;
class Gps;

enum class Screen : uint8_t { Lock, Home, Messages, Nodes, Map, Hunt, Gps, Settings };

// A rectangle of the screen that needs sending to the panel.
struct Area {
    int x, y, w, h;
};

// Compares rows [y, y + rows) of a 16-bit frame with what the panel last got. Returns false if nothing
// changed; otherwise sets out to the smallest rectangle holding the changes and records them in shown.
bool changedArea(const uint16_t *frame, uint16_t *shown, int width, int y, int rows, Area &out);

// Shown while the firmware starts, before the App runs.
// progress: 0..1 for the boot bar under the status line, < 0 for none
void drawSplash(lgfx::LGFXBase &g, const char *status, const char *version, float progress = -1);
// The boot bar alone, for redrawing it as it creeps along between steps
constexpr int SPLASH_BAR_X = 222, SPLASH_BAR_Y = 146, SPLASH_BAR_W = 220, SPLASH_BAR_H = 6;
void drawSplashBar(lgfx::LGFXBase &g, float progress);

class App
{
  public:
    Model model;
    Settings *settings = nullptr; // the settings screens, when the firmware provides them
    Nodes *nodes = nullptr;       // the node list and details
    Chats *chats = nullptr;       // conversations
    MapView *map = nullptr;       // node positions
    Hunt *hunt = nullptr;         // live signal, for finding dead zones
    Gps *gps = nullptr;           // fix, satellites, position

    void input(Key k, char c = 0);
    void tick(uint32_t nowMs);
    void draw(lgfx::LGFXBase &g);
    void drawFrame(lgfx::LGFX_Sprite &g); // the current screen with any message over it
    void lock();                          // straight to the lock screen

    Screen screen() const { return _screen; }
    int selected() const { return _index; }
    bool animating() const;
    // A short message over whatever screen is showing, e.g. what a button shortcut did
    void say(const char *msg, uint32_t now) { _toast.say(msg, now); }
    // A download in the background (an update, map tiles): a bar along the bottom of every screen until
    // progressDone(). percent < 0: started, size not known yet. detail: e.g. "120 of 840", or nullptr.
    void progress(const char *label, int percent, const char *detail = nullptr)
    {
        snprintf(_progLabel, sizeof(_progLabel), "%s", label);
        snprintf(_progDetail, sizeof(_progDetail), "%s", detail ? detail : "");
        _progPct = percent < 0 ? -1 : percent > 100 ? 100 : percent;
        _progOn = true;
    }
    void progressDone() { _progOn = false; }
    bool showingProgress() const { return _progOn; }
    // A theme picked on the lock screen (the Wubb Easter egg), for the firmware to apply and save; -1 if none
    int takeThemeRequest()
    {
        const int id = _themeRequest;
        _themeRequest = -1;
        return id;
    }

    void batteryLine(char *buf, size_t n) const; // the lock screen's charging or time-left line

  private:
    void open(Screen s);
    void goHome() { _screen = Screen::Home; }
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
    Notice _toast;
    bool _progOn = false;
    int _progPct = -1;
    char _progLabel[40] = "", _progDetail[32] = "";
    void drawProgress(lgfx::LGFXBase &g);
    bool _hint = false;
    char _typed[4] = {}; // the last letters typed on the lock screen
    int _themeRequest = -1;
};

} // namespace pagerui
