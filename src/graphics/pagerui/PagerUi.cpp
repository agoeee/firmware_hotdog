// Connects the pager UI to Meshtastic: panel, wheel and keyboard, incoming texts, device status.
#include "configuration.h"

#if defined(PAGER_UI)
#include "BluetoothStatus.h"
#include "Channels.h"
#include "GPSStatus.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PagerAdmin.h"
#include "PagerChatBackend.h"
#include "PagerGps.h"
#include "PagerHunt.h"
#include "PagerMap.h"
#include "PagerNfc.h"
#include "PagerNodesBackend.h"
#include "PagerOta.h"
#include "PagerPower.h"
#include "PagerSd.h"
#include "PagerSettings.h"
#include "PagerTheme.h"
#include "PagerTileFetch.h"
#include "PagerTiles.h"
#include "PagerUi.h"
#include "PagerUiCore.h"
#include "Power.h"
#include "PowerStatus.h"
#include "SPILock.h"
#include "concurrency/OSThread.h"
#if !MESHTASTIC_EXCLUDE_GPS
#include "gps/GPS.h"
#endif
#include "gps/RTC.h"
#include "input/InputBroker.h"
#include "main.h"
#include "mesh/Default.h"
#include "mesh/Throttle.h"
#include "modules/ExternalNotificationModule.h"
#include "modules/TextMessageModule.h"
#include "sleep.h"
#include <LovyanGFX.hpp>
#if HAS_WIFI
#include "mesh/wifi/WiFiAPClient.h"
#include <WiFi.h>
#endif
#include <esp_heap_caps.h>
#include <new>
#include <time.h>

PagerStats pagerStats;

namespace
{

// Same panel settings as Meshtastic's own driver for this board (TFTDisplay.cpp).
class PagerPanel : public lgfx::LGFX_Device
{
    lgfx::Panel_ST7796 _panelInstance;
    lgfx::Bus_SPI _bus;
    lgfx::Light_PWM _light;

  public:
    PagerPanel()
    {
        auto bus = _bus.config();
        bus.spi_host = ST7796_SPI_HOST;
        bus.spi_mode = 0;
        bus.freq_write = SPI_FREQUENCY;
        bus.freq_read = SPI_READ_FREQUENCY;
        bus.spi_3wire = false;
        bus.use_lock = true;
        bus.dma_channel = SPI_DMA_CH_AUTO;
        bus.pin_sclk = ST7796_SCK;
        bus.pin_mosi = ST7796_SDA;
        bus.pin_miso = ST7796_MISO;
        bus.pin_dc = ST7796_RS;
        _bus.config(bus);
        _panelInstance.setBus(&_bus);

        auto panel = _panelInstance.config();
        panel.pin_cs = ST7796_CS;
        panel.pin_rst = ST7796_RESET;
        panel.pin_busy = ST7796_BUSY;
        panel.panel_width = TFT_WIDTH;
        panel.panel_height = TFT_HEIGHT;
        panel.offset_x = TFT_OFFSET_X;
        panel.offset_y = TFT_OFFSET_Y;
        panel.offset_rotation = TFT_OFFSET_ROTATION;
        panel.readable = true;
        panel.invert = true;
        panel.rgb_order = false;
        panel.bus_shared = true;
        _panelInstance.config(panel);

        auto light = _light.config();
        light.pin_bl = ST7796_BL;
        light.invert = false;
        light.freq = 44100;
        light.pwm_channel = 7;
        _light.config(light);
        _panelInstance.setLight(&_light);
        setPanel(&_panelInstance);
    }

    // Write clock for the next init(). The bus runs from the 80 MHz APB clock, so a request below 80 MHz
    // lands on 40 MHz (the board's 75 MHz setting gives 40).
    void setWriteFreq(uint32_t hz)
    {
        auto bus = _bus.config();
        bus.freq_write = hz;
        _bus.config(bus);
    }
};

// Writes a pattern of hard edges and reads it back at the slow, safe read clock: true if every pixel
// survived. Run with the backlight off, so nothing shows.
bool panelPassesWriteTest(lgfx::LGFX_Device &p)
{
    constexpr int W = 64, H = 4;
    static uint16_t sent[W * H], back[W * H];
    uint32_t seed = 0x9E3779B9;
    for (int i = 0; i < W * H; i++) {
        seed = seed * 1664525 + 1013904223;
        sent[i] = (i & 1) ? (uint16_t)(seed >> 16) : (i & 2 ? 0xFFFF : 0x0000); // full swings and noise
    }
    p.pushImage(0, 0, W, H, (lgfx::swap565_t *)sent);
    p.readRect(0, 0, W, H, (lgfx::swap565_t *)back);
    for (int i = 0; i < W * H; i++)
        if (sent[i] != back[i])
            return false;
    return true;
}
uint32_t panelWriteMhz = 0; // what the panel ended up running at, for Diagnostics

// Shared by the boot screen and the UI thread, so the panel is set up once.
PagerPanel *sharedPanel;
lgfx::LGFX_Sprite *sharedCanvas;

void setupDisplay()
{
    if (sharedPanel)
        return;
    pagerLoadTheme(); // before the boot screen, so the right mascot greets
    sharedPanel = new PagerPanel();
    {
        concurrency::LockGuard guard(spiLock);
        // Twice the board's clock if this panel takes it: every frame then goes out in half the time,
        // and the bus it shares with the radio and SD card is free sooner. A write-and-read-back test
        // decides; on any mismatch it falls back to the board's setting.
        sharedPanel->setWriteFreq(80000000);
        sharedPanel->init();
        sharedPanel->setBrightness(0);
        panelWriteMhz = 80;
        if (!panelPassesWriteTest(*sharedPanel)) {
            LOG_WARN("PagerUi: panel garbles writes at 80 MHz, using the board's clock");
            sharedPanel->setWriteFreq(SPI_FREQUENCY);
            sharedPanel->init();
            sharedPanel->setBrightness(0);
            panelWriteMhz = SPI_FREQUENCY >= 80000000 ? 80 : 40;
        }
        LOG_INFO("PagerUi: panel writes at %u MHz", (unsigned)panelWriteMhz);
        // The panel's offset_rotation already gives landscape; 2 turns it upside down
        sharedPanel->setRotation(config.display.flip_screen ? 2 : 0);
        sharedPanel->fillScreen(0);
    }
    sharedCanvas = new lgfx::LGFX_Sprite(sharedPanel);
    sharedCanvas->setPsram(true);
    sharedCanvas->setColorDepth(16);
    if (!sharedCanvas->createSprite(pagerui::WIDTH, pagerui::HEIGHT))
        LOG_ERROR("PagerUi: no memory for the screen buffer");
}

// The GPS screen's view of the firmware
class FirmwareGps : public pagerui::GpsBackend
{
  public:
    void read(pagerui::GpsInfo &i) override
    {
#if !MESHTASTIC_EXCLUDE_GPS
        i.present = gps != nullptr;
#endif
        i.enabled = config.position.gps_mode == meshtastic_Config_PositionConfig_GpsMode_ENABLED;
        i.fixed = config.position.fixed_position;
        if (!gpsStatus)
            return;
        i.fix = gpsStatus->getHasLock();
        i.satellites = (uint8_t)gpsStatus->getNumSatellites();
        i.lat = gpsStatus->getLatitude();
        i.lon = gpsStatus->getLongitude();
        i.alt = gpsStatus->getAltitude();
        i.track = gpsStatus->getHeading();
        const uint32_t last = gpsStatus->getLastFixMillis();
        i.fixAgeMs = last ? (millis() - last) | 1 : 0; // never 0 once there was a fix
        i.fixType = (uint8_t)localPosition.fix_type;
        i.hdop = localPosition.HDOP;
        i.speedKmh = localPosition.ground_speed;
    }
    bool imperial() override { return config.display.units == meshtastic_Config_DisplayConfig_DisplayUnits_IMPERIAL; }
    void sendPosition(char *note, size_t n) override
    {
        if (!service) {
            snprintf(note, n, "not ready yet");
            return;
        }
        switch (service->trySendPosition(NODENUM_BROADCAST, false)) {
        case MeshService::PingResult::Position:
            snprintf(note, n, "position sent to the mesh");
            break;
        case MeshService::PingResult::NodeInfo:
            snprintf(note, n, "no position yet - sent node info");
            break;
        default:
            snprintf(note, n, "could not send right now");
            break;
        }
    }
};
FirmwareGps gpsBackend;

#if defined(HAS_SDCARD)
class SdTiles : public pagerui::TileSource
{
  public:
    bool tile(int z, int x, int y, uint8_t *buf, size_t cap, size_t &len, bool &png) override
    {
        return pagerReadTile(z, x, y, buf, cap, &len, &png);
    }
    bool download(int z, double lat, double lon, char *note, size_t n) override { return pagerTilesStart(z, lat, lon, note, n); }
};
#endif

// The screens keep sizeable buffers (node lists, map positions, staged settings): PSRAM has room to spare
template <class T, class... Args> T *inPsram(Args &&...args)
{
    void *mem = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM);
    return mem ? new (mem) T(static_cast<Args &&>(args)...) : new T(static_cast<Args &&>(args)...);
}

// The map's tile layer: a PSRAM sprite it draws tiles into, and a buffer for one tile's file
pagerui::MapView *makeMap()
{
    pagerui::TileSource *tiles = nullptr;
    lgfx::LGFX_Sprite *bg = nullptr;
    uint8_t *buf = nullptr;
    constexpr size_t TILE_CAP = 96 * 1024;
#if defined(HAS_SDCARD)
    bg = new lgfx::LGFX_Sprite(sharedPanel);
    bg->setPsram(true);
    bg->setColorDepth(16);
    buf = (uint8_t *)heap_caps_malloc(TILE_CAP, MALLOC_CAP_SPIRAM);
    if (bg->createSprite(pagerui::WIDTH, pagerui::HEIGHT) && buf) {
        tiles = new SdTiles();
    } else { // no room: the map still works, as a grid
        delete bg;
        bg = nullptr;
        free(buf);
        buf = nullptr;
    }
#endif
    return inPsram<pagerui::MapView>(pagerNodesBackend(), tiles, bg, buf, TILE_CAP);
}

// Shortcuts the firmware carries out itself (BOOT double/triple press, Fn keys). The standard screen
// announces them; MeshDog does too. SystemCommands swallows most of them before the UI's own observer
// runs, so a second observer, registered before SystemCommands, notes them and lets them through.
enum class Shortcut : uint8_t { None, Brighter, Dimmer, Gps, Mute, Bluetooth, Ping, Reboot, Shutdown, Reset };
Shortcut pendingShortcut = Shortcut::None;
int shortcutSteps = 0; // brightness presses not yet applied, + brighter, - dimmer

Shortcut classify(const InputEvent *e)
{
    switch (e->kbchar) {
    case INPUT_BROKER_MSG_BRIGHTNESS_UP:
        return Shortcut::Brighter;
    case INPUT_BROKER_MSG_BRIGHTNESS_DOWN:
        return Shortcut::Dimmer;
    case INPUT_BROKER_MSG_MUTE_TOGGLE:
        return Shortcut::Mute;
    case INPUT_BROKER_MSG_BLUETOOTH_TOGGLE:
        return Shortcut::Bluetooth;
    case INPUT_BROKER_MSG_REBOOT:
        return Shortcut::Reboot;
    default:
        break;
    }
    switch (e->inputEvent) {
    case INPUT_BROKER_GPS_TOGGLE:
    case INPUT_BROKER_PRIVACY_TOGGLE:
        return Shortcut::Gps;
    case INPUT_BROKER_SEND_PING:
        return Shortcut::Ping;
    case INPUT_BROKER_SHUTDOWN:
        return Shortcut::Shutdown;
    case INPUT_BROKER_FACTORY_RST:
        return Shortcut::Reset;
    default:
        return Shortcut::None;
    }
}

concurrency::OSThread *uiThreadForShortcuts = nullptr;

struct EarlyInput {
    int onInput(const InputEvent *e)
    {
        const Shortcut s = classify(e);
        if (s == Shortcut::Brighter || s == Shortcut::Dimmer)
            shortcutSteps += s == Shortcut::Brighter ? 1 : -1;
        else if (s != Shortcut::None)
            pendingShortcut = s; // read back once the firmware has acted on it
        if (s == Shortcut::Reset)
            pagerChatStopSaving(); // flash is about to be wiped
        if (s != Shortcut::None && uiThreadForShortcuts)
            uiThreadForShortcuts->setIntervalFromNow(0);
        return 0; // never consumes: the firmware still does the work
    }
    CallbackObserver<EarlyInput, const InputEvent *> observer{this, &EarlyInput::onInput};
};
EarlyInput earlyInput;

// The boot screen's bar: start-up runs on core 1 in one go, so a small task on core 0 keeps the bar moving
// until the UI's first frame replaces the boot screen. It draws only the bar, straight to the panel, and
// only when the bus is free at that moment (it never waits for the lock, so it never holds anyone up).
constexpr int BOOT_STEPS = 4; // the start-up's status lines
int bootStep = 0;
volatile float bootTarget = 0, bootShown = 0;
volatile bool bootOver = false;
TaskHandle_t bootTask = nullptr;

void bootBarTask(void *)
{
    while (!bootOver) {
        vTaskDelay(pdMS_TO_TICKS(80));
        const float next = bootShown + (bootTarget - bootShown) * 0.04f;
        if (next - bootShown < 0.002f && bootShown < bootTarget)
            continue; // too small a step to see
        bootShown = next;
        if (spiLock->lock(0)) {
            if (!bootOver)
                pagerui::drawSplashBar(*sharedPanel, bootShown);
            spiLock->unlock();
        }
    }
    bootTask = nullptr;
    vTaskDelete(nullptr);
}

class PagerUiThread : public concurrency::OSThread
{
  public:
    PagerUiThread() : concurrency::OSThread("PagerUi"), _panel(*sharedPanel), _canvas(*sharedCanvas)
    {
        // Copy of what the panel shows. The first frame is sent whole (the boot screen may be up), then only changes.
        _shown = (uint16_t *)heap_caps_calloc(pagerui::WIDTH * pagerui::HEIGHT, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
        _lastActivity = millis();
        _app.settings = inPsram<pagerui::Settings>(pagerSettingsBackend());
        _app.nodes = inPsram<pagerui::Nodes>(pagerNodesBackend());
        _app.chats = inPsram<pagerui::Chats>(pagerChatStore(), pagerChatBackend());
        _app.map = makeMap();
        pagerHuntLog().cardReady = pagerSdCardReady;
        _app.hunt = inPsram<pagerui::Hunt>(pagerHuntLog(), pagerNodesBackend());
        _app.gps = inPsram<pagerui::Gps>(gpsBackend);
        if (inputBroker)
            _inputObserver.observe(inputBroker);
        if (textMessageModule)
            _textObserver.observe(textMessageModule);
        _sleepObserver.observe(&notifyDeepSleep);
        _rebootObserver.observe(&notifyReboot);
        _lightSleepObserver.observe(&notifyLightSleep);
    }

  protected:
    int32_t runOnce() override
    {
        bootOver = true; // the UI draws from here on: the boot bar's task ends
        if (_poweringOff)
            return 1000;
        const uint32_t now = millis();
        announceShortcut(now);
        if (_brightnessChangedAt && Throttle::hasElapsed(_brightnessChangedAt, 3000)) {
            pagerStoreBrightness(_brightness); // one write for a run of presses
            _brightnessChangedAt = 0;
        }
        // Clamped, so an "always on" setting does not overflow into a short timeout
        // (and 10 minutes when unset, whatever the role: routers default to 1 s for screens nobody watches)
        const uint32_t timeoutMs = Default::getConfiguredOrDefaultMs(config.display.screen_on_secs, 10 * 60);
        if (_awake && (_app.screen() == pagerui::Screen::Hunt || pagerNfcBusy()))
            _lastActivity = now; // Signal Hunt is read while walking, hands off the keys; a tag is held, not typed
        if (_awake && !_app.model.pairingPin[0] && Throttle::hasElapsed(_lastActivity, timeoutMs))
            sleepScreen();

        // Status changes rarely; once a second is enough, and also catches pairing while dark.
        if (!_refreshedAt || Throttle::hasElapsed(_refreshedAt, 1000)) {
            _refreshedAt = now;
            refreshModel();
            _dirty = true;
        }
        pagerChatService(now);                            // saves history once changes settle, screen on or off
        if (pagerChatStore().version() != _chatVersion) { // a message, or a delivery receipt
            _chatVersion = pagerChatStore().version();
            _dirty = true;
        }
        if (pagerHuntLog().version() != _huntVersion) { // a packet heard, for Signal Hunt
            _huntVersion = pagerHuntLog().version();
            _dirty |= _app.screen() == pagerui::Screen::Hunt;
        }
        if (pagerNfcBusy()) { // looking for an NFC tag: run the reader every pass, stop if the screen went dark
            char note[72];
            if (!_awake) {
                pagerNfcStop();
            } else if (pagerNfcPoll(note, sizeof(note))) {
                _app.progressDone();
                _app.say(note, now);
                _settingsRefreshAt = now; // a channel added shows once the firmware has applied it
                _dirty = true;
            }
        }
        if (_settingsRefreshAt && Throttle::hasElapsed(_settingsRefreshAt, 2000)) {
            _settingsRefreshAt = 0;
            if (_app.settings) {
                _app.settings->refreshIfClean();
                _dirty = true;
            }
        }
        if (!_awake)
            return 1000; // a wake runs the thread at once, so dark it only needs to tick over

        _app.tick(now);
        if (const int id = _app.takeThemeRequest(); id >= 0)
            pagerStoreTheme(id);            // the lock-screen Easter egg: save it like a Settings change
        if (pagerui::themeId() != _theme) { // a new look: every pixel changes, so send the next frame whole
            _theme = pagerui::themeId();
            _fullFrame = true;
            _dirty = true;
        }
        if (_dirty || _app.animating()) {
            _dirty = false;
            const uint32_t t0 = micros();
            _app.drawFrame(_canvas);
            const uint32_t drawUs = micros() - t0;
            _win.frames++;
            _win.drawUs += drawUs;
            if (drawUs > _win.drawMaxUs)
                _win.drawMaxUs = drawUs;
            present();
        }
        sample(now);
        if (pagerNfcBusy())
            return 15; // the reader's state machine wants frequent turns while it looks
        if (!_app.animating())
            return 100;
        if (_app.screen() == pagerui::Screen::Lock) // lively for a while, then a calmer pace to save power
            return Throttle::isWithinTimespanMs(_lastActivity, 20000) ? 80 : 200;
        // Home slides its cards; elsewhere only a cursor blinks or a notice times out
        return _app.screen() == pagerui::Screen::Home ? 30 : 250;
    }

  private:
    // A shortcut the firmware carried out (see EarlyInput): light the screen and say what happened.
    void announceShortcut(uint32_t now)
    {
        const int steps = shortcutSteps;
        const Shortcut s = pendingShortcut;
        if (!steps && s == Shortcut::None)
            return;
        shortcutSteps = 0;
        pendingShortcut = Shortcut::None;
        wake();
        char msg[32];
        if (steps) {
            int b = (int)_brightness + steps * 32;
            _brightness = (uint8_t)(b < 16 ? 16 : b > 255 ? 255 : b);
            {
                concurrency::LockGuard guard(spiLock);
                _panel.setBrightness(_brightness);
            }
            _brightnessChangedAt = now ? now : 1; // remembered once the keys stop
            snprintf(msg, sizeof(msg), "brightness %d%%", _brightness * 100 / 255);
            _app.say(msg, now);
        }
        const char *say = nullptr;
        switch (s) {
        case Shortcut::Gps:
            say = config.position.gps_mode == meshtastic_Config_PositionConfig_GpsMode_ENABLED ? "GPS on" : "GPS off";
            break;
        case Shortcut::Mute:
            if (externalNotificationModule && moduleConfig.external_notification.enabled)
                say = externalNotificationModule->getMute() ? "alerts muted" : "alerts on";
            break;
        case Shortcut::Bluetooth:
            say = config.bluetooth.enabled ? "Bluetooth on - restarting..." : "Bluetooth off";
            break;
        case Shortcut::Ping:
            say = "position sent to the mesh";
            break;
        case Shortcut::Reboot:
            say = "restarting...";
            break;
        case Shortcut::Shutdown:
            say = "shutting down...";
            break;
        case Shortcut::Reset:
            say = "factory reset - restarting...";
            break;
        default:
            break;
        }
        if (say)
            _app.say(say, now);
        _dirty = true;
    }

    struct Window { // one second of measurements
        uint32_t frames = 0, drawUs = 0, drawMaxUs = 0, busUs = 0, bytes = 0;
    };

    // Publishes the last second's numbers, and logs them to the serial console once a minute
    void sample(uint32_t now)
    {
        if (Throttle::isWithinTimespanMs(_winStart, 1000))
            return;
        const uint32_t span = now - _winStart;
        pagerStats.fps = _win.frames * 1000 / span;
        pagerStats.drawAvgUs = _win.frames ? _win.drawUs / _win.frames : 0;
        pagerStats.drawMaxUs = _win.drawMaxUs;
        pagerStats.busMsPerSec = _win.busUs / span;
        pagerStats.bytesPerSec = (uint32_t)((uint64_t)_win.bytes * 1000 / span);
        pagerStats.freeRam = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        pagerStats.minFreeRam = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
        pagerStats.freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        pagerStats.stackLeft = uxTaskGetStackHighWaterMark(nullptr); // the loop task this thread runs on
        _win = Window();
        _winStart = now;
        if (now - _loggedAt >= 60000) {
            _loggedAt = now;
            LOG_INFO("MeshDog: %u fps, draw %u/%u us, bus %u ms/s, %u B/s, RAM %u (min %u), PSRAM %u, stack %u, saves %u",
                     pagerStats.fps, pagerStats.drawAvgUs, pagerStats.drawMaxUs, pagerStats.busMsPerSec, pagerStats.bytesPerSec,
                     pagerStats.freeRam, pagerStats.minFreeRam, pagerStats.freePsram, pagerStats.stackLeft, pagerChatSaves());
        }
    }

    // Sends only what changed, in horizontal bands. The radio and SD card share this bus, so it is held
    // for one band at a time (at most 15 KB, 1.5 to 3 ms): a packet waiting to be read waits no longer.
    template <class F> void onBus(F f)
    {
        concurrency::LockGuard guard(spiLock);
        const uint32_t t0 = micros();
        f();
        _win.busUs += micros() - t0;
    }

    void present()
    {
        const uint16_t *frame = (const uint16_t *)_canvas.getBuffer();
        if (!frame)
            return;
        if (_panelAsleep) {
            onBus([&] {
                _panel.wakeup();
                delay(5); // the controller needs 5 ms after sleep out before it takes pixels
            });
            _panelAsleep = false;
        }
        if (!_shown || _fullFrame) { // after a wake the panel's picture is not to be trusted: send it all
            if (_shown)
                memcpy(_shown, frame, pagerui::WIDTH * pagerui::HEIGHT * sizeof(uint16_t));
            onBus([&] { _canvas.pushSprite(0, 0); });
            _fullFrame = false;
            _win.bytes += pagerui::WIDTH * pagerui::HEIGHT * 2;
        } else {
            constexpr int BAND = 16;
            pagerui::Area area;
            for (int y = 0; y < pagerui::HEIGHT; y += BAND) {
                const int rows = pagerui::HEIGHT - y < BAND ? pagerui::HEIGHT - y : BAND;
                if (pagerui::changedArea(frame, _shown, pagerui::WIDTH, y, rows, area)) {
                    onBus([&] {
                        _panel.setClipRect(area.x, area.y, area.w, area.h);
                        _canvas.pushSprite(0, 0);
                        _panel.clearClipRect();
                    });
                    _win.bytes += area.w * area.h * 2;
                }
            }
        }
        if (!_lit) {
            onBus([&] { _panel.setBrightness(_brightness); });
            _lit = true;
        }
    }

    // Backlight off and the controller in sleep; it keeps the picture for the next wake.
    void panelOff()
    {
        concurrency::LockGuard guard(spiLock);
        _panel.setBrightness(0);
        _panel.sleep();
        _panelAsleep = true;
        _lit = false;
        pagerPowerScreen(false);
    }

    // Power saving can put the chip into light sleep: go dark first rather than freeze lit
    int onLightSleep(void *)
    {
        if (_awake)
            sleepScreen();
        return 0;
    }

    int onReboot(void *)
    {
        pagerChatFlush();
        return 0;
    }

  public:
    void powerOff() { onDeepSleep(nullptr); }

  private:
    int onDeepSleep(void *)
    {
        pagerChatFlush();
        _poweringOff = true;
        _awake = false;
        panelOff();
        return 0;
    }

    void wake()
    {
        _lastActivity = millis();
        if (!_awake) {
            _awake = true;
            pagerPowerScreen(true); // full speed for drawing, keyboard light back
            _dirty = true;
            _fullFrame = true; // what the panel kept through sleep is not to be trusted
        }
        setIntervalFromNow(0);
        runASAP = true;
    }

    void sleepScreen()
    {
        _awake = false;
        _app.lock();
        panelOff();
    }

    void refreshModel()
    {
        auto &m = _app.model;
        snprintf(m.name, sizeof(m.name), "%s", owner.long_name);
        snprintf(m.shortName, sizeof(m.shortName), "%s", owner.short_name);
        snprintf(m.channel, sizeof(m.channel), "%s", channels.getName(channels.getPrimaryIndex()));
        m.nodesTotal = nodeDB->getNumMeshNodes();
        m.nodesOnline = nodeDB->getNumOnlineMeshNodes();
        m.regionUnset = config.lora.region == meshtastic_Config_LoRaConfig_RegionCode_UNSET;
        if (powerStatus) {
            m.battery = powerStatus->getHasBattery() ? powerStatus->getBatteryChargePercent() : -1;
            m.charging = powerStatus->getIsCharging();
            // Plugged in or unplugged: show the charging state on the lock screen, once the new state has
            // held for 3 s (a loose cable flickering would otherwise keep the screen lit)
            const bool usb = powerStatus->getHasUSB();
            _usbStable = usb == _usbLast ? (_usbStable < 255 ? _usbStable + 1 : 255) : 0;
            _usbLast = usb;
            if (_usbStable == 3 && usb != m.usb) {
                if (_powerKnown)
                    wake();
                m.usb = usb;
            }
            if (!_powerKnown && _usbStable >= 1) {
                m.usb = usb;
                _powerKnown = true;
            }
        }
        PowerGauge gauge;
        if (_awake && powerReadGauge(gauge)) { // only drawn while lit
            m.minutesLeft = gauge.minutesToEmpty;
            m.minutesToFull = gauge.minutesToFull;
        }
        pagerPowerScreen(_awake, true);                                  // WiFi switched on while dark wants full speed
        if (!_brightnessChangedAt && _brightness != pagerBrightness()) { // a new level from Settings
            _brightness = pagerBrightness();
            if (_lit)
                onBus([&] { _panel.setBrightness(_brightness); });
        }
        // Downloads over WiFi: a progress bar while they run, then a note on how they ended. The update
        // comes first if both run; it keeps the screen lit, as a restart follows it.
        char note[72], detail[32];
        bool done, restart;
        int pct;
        bool shown = false;
        if (pagerOtaStatus(note, sizeof(note), done, restart, pct)) {
            if (!_awake)
                wake();
            if (done) {
                _app.say(note, millis());
            } else {
                _app.progress(note, pct);
                shown = true;
            }
            if (restart && !rebootAtMsec)
                rebootAtMsec = millis() + 3000; // the usual restart: chats and settings are saved first
        }
        if (pagerTilesStatus(note, sizeof(note), done, pct, detail, sizeof(detail))) {
            if (done) {
                if (_awake)
                    _app.say(note, millis());
                if (_app.map)
                    _app.map->reloadTiles();
            } else if (!shown) {
                _app.progress(note, pct, detail);
                shown = true;
            }
        }
        if (!shown && pagerNfcBusy()) {
            int left;
            pagerNfcStatus(note, sizeof(note), pct, left);
            snprintf(detail, sizeof(detail), "%d s", left);
            _app.progress(note, pct, detail);
            shown = true;
        }
        if (!shown)
            _app.progressDone();
        m.gpsFix = gpsStatus && gpsStatus->getHasLock();
        m.signal = pagerSignalBars();
        m.unread = pagerChatStore().unreadTotal();

        const uint32_t local = getValidTime(RTCQualityDevice, true);
        m.hour = -1;
        if (local) {
            const time_t t = local;
            struct tm parts;
            gmtime_r(&t, &parts);
            m.hour = (int8_t)parts.tm_hour;
            if (config.display.use_12h_clock) {
                const int h = parts.tm_hour % 12;
                snprintf(m.clock, sizeof(m.clock), "%d:%02d", h ? h : 12, parts.tm_min);
            } else {
                snprintf(m.clock, sizeof(m.clock), "%02d:%02d", parts.tm_hour, parts.tm_min);
            }
            strftime(m.date, sizeof(m.date), "%a, %b %d", &parts);
        }

        using State = meshtastic::BluetoothStatus::ConnectionState;
        const State state = bluetoothStatus ? bluetoothStatus->getConnectionState() : State::DISCONNECTED;
        m.btConnected = state == State::CONNECTED;
#if HAS_WIFI
        m.wifiConnected = isWifiAvailable() && WiFi.isConnected();
        pagerui::wifiOnline = m.wifiConnected;
#endif
        if (state == State::PAIRING) {
            const std::string pin = bluetoothStatus->getPasskey();
            snprintf(m.pairingPin, sizeof(m.pairingPin), "%06ld", strtol(pin.c_str(), nullptr, 10)); // keep leading zeros
            wake();
        } else {
            m.pairingPin[0] = 0;
        }
    }

    int onInput(const InputEvent *e)
    {
        if (e->inputEvent == INPUT_BROKER_NONE && !e->kbchar)
            return 0; // e.g. the keyboard light shortcut
        if (classify(e) != Shortcut::None)
            return 0; // the firmware's to carry out; EarlyInput already noted it
        const bool wheel = e->source && strcmp(e->source, "RotaryEncoder") == 0;
        const bool wasAwake = _awake;
        wake();
        if (!wasAwake)
            return 0; // the first touch only lights the screen

        using pagerui::Key;
        switch (e->inputEvent) {
        // Meshtastic's pager defaults report wheel turns as USER_PRESS / ALT_PRESS; BOOT also sends USER_PRESS.
        case INPUT_BROKER_USER_PRESS:
            _app.input(wheel ? Key::Next : Key::Button);
            break;
        case INPUT_BROKER_ALT_PRESS:
            _app.input(Key::Prev);
            break;
        case INPUT_BROKER_DOWN:
        case INPUT_BROKER_RIGHT:
            _app.input(Key::Next);
            break;
        case INPUT_BROKER_UP:
        case INPUT_BROKER_LEFT:
            _app.input(Key::Prev);
            break;
        case INPUT_BROKER_SELECT:
            _app.input(Key::Press);
            break;
        case INPUT_BROKER_BACK:
            _app.input(Key::Back);
            break;
        case INPUT_BROKER_CANCEL: // Alt+Backspace
            _app.input(Key::Cancel);
            break;
        default:
            if (e->kbchar == INPUT_BROKER_MSG_DELETE_WORD) // Backspace held: the keyboard sends this instead
                _app.input(Key::DeleteWord);
            else if (e->kbchar >= 0x20 && e->kbchar < 0x7F)
                _app.input(Key::Char, (char)e->kbchar);
            break;
        }
        _dirty = true;
        return 0;
    }

  public:
    void motionWake() { wake(); } // the device was picked up, with wake on motion set
  private:
    int onText(const meshtastic_MeshPacket *p)
    {
        if (isFromUs(p) || p->decoded.emoji)
            return 0;
        pagerChatReceived(*p);
        _app.model.unread = pagerChatStore().unreadTotal();
        // With bell alerts on, a bell gets through a muted channel, as in the standard firmware
        if (!isMutedForPacket(*p) || MeshService::isAlertPayload(*p)) {
            wake();
            pagerHapticMessage(p->to == nodeDB->getNodeNum(),
                               memchr(p->decoded.payload.bytes, '\a', p->decoded.payload.size) != nullptr);
        }
        _dirty = true;
        return 0;
    }

    PagerPanel &_panel;
    lgfx::LGFX_Sprite &_canvas;
    pagerui::App _app;
    uint16_t *_shown = nullptr;
    CallbackObserver<PagerUiThread, void *> _sleepObserver{this, &PagerUiThread::onDeepSleep};
    CallbackObserver<PagerUiThread, void *> _rebootObserver{this, &PagerUiThread::onReboot};
    CallbackObserver<PagerUiThread, void *> _lightSleepObserver{this, &PagerUiThread::onLightSleep};
    uint32_t _chatVersion = 0;
    uint32_t _huntVersion = 0;
    CallbackObserver<PagerUiThread, const InputEvent *> _inputObserver{this, &PagerUiThread::onInput};
    CallbackObserver<PagerUiThread, const meshtastic_MeshPacket *> _textObserver{this, &PagerUiThread::onText};
    uint32_t _lastActivity = 0;
    uint32_t _refreshedAt = 0;
    bool _awake = true;
    uint32_t _settingsRefreshAt = 0;
    bool _lit = false;
    bool _dirty = true;
    bool _panelAsleep = false;
    bool _poweringOff = false;
    bool _fullFrame = true;
    bool _powerKnown = false; // USB state read once, so the first read is not taken for a plug-in
    bool _usbLast = false;
    uint8_t _usbStable = 0; // seconds the USB state has held
    uint8_t _brightness = pagerBrightness();
    uint32_t _brightnessChangedAt = 0;
    Window _win;
    uint32_t _winStart = 0, _loggedAt = 0;
    int _theme = pagerui::themeId();
};

PagerUiThread *pagerUiThread;

} // namespace

void showPagerBootStatus(const char *status)
{
    setupDisplay();
    // Threads only run once setup() returns, so the UI cannot have drawn yet
    if (!sharedCanvas->getBuffer())
        return;
    static bool otaChecked = false;
    if (!otaChecked) { // an update installed over WiFi is finished first (it restarts when done)
        otaChecked = true;
        pagerOtaFinishAtBoot(showPagerBootStatus);
    }
    // Each step fills the bar a little further; between steps the bar creeps on towards the next one,
    // so a slow step never looks frozen
    const float base = ++bootStep / (float)(BOOT_STEPS + 1);
    if (bootShown < base)
        bootShown = base;
    bootTarget = (bootStep + 1) / (float)(BOOT_STEPS + 1) * 0.97f;
    pagerui::drawSplash(*sharedCanvas, status, "v" xstr(APP_VERSION_SHORT), bootShown);
    {
        concurrency::LockGuard guard(spiLock);
        sharedCanvas->pushSprite(0, 0);
        sharedPanel->setBrightness(pagerBrightness());
    }
    if (!bootTask)
        xTaskCreatePinnedToCore(bootBarTask, "meshdogBoot", 3072, nullptr, 1, &bootTask, 0);
}

void pagerUiDeepSleep()
{
    if (pagerUiThread)
        pagerUiThread->powerOff();
}

uint32_t pagerPanelMhz()
{
    return panelWriteMhz;
}

void pagerUiMotionWake()
{
    if (pagerUiThread)
        pagerUiThread->motionWake();
}

void pagerUiEarlyInput()
{
    if (inputBroker)
        earlyInput.observer.observe(inputBroker);
}

void setupPagerUi()
{
    setupDisplay();
    pagerUiThread = new PagerUiThread();
    uiThreadForShortcuts = pagerUiThread;
}
#endif
