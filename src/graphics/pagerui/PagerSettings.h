// Every Meshtastic setting the web client offers, browsed and edited with the wheel and keyboard.
// Edits go to a staged copy; nothing reaches the device until the user saves, which hands both
// copies to the backend. Builds on a PC as well as the device (no Arduino or firmware calls).
#pragma once
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include "meshtastic/admin.pb.h"
#include "meshtastic/localonly.pb.h"
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{
// Whether WiFi is connected right now, kept current by the firmware: Update over WiFi shows only then
extern bool wifiOnline;

struct Choice {
    int32_t value;
    const char *label;
};

constexpr int CHANNELS = 8;

// Everything the settings screens can change.
struct Staged {
    meshtastic_LocalConfig config;
    meshtastic_LocalModuleConfig module;
    meshtastic_User owner;
    meshtastic_Channel channel[CHANNELS];
    char ringtone[231];
    meshtastic_Position fixed; // used while config.position.fixed_position is on
    uint8_t uiTheme;           // MeshDog's own: the look, applied without a restart
    uint8_t uiLargeText;       // MeshDog's own: 1 for large text
    uint8_t uiKeyboardLight;   // the device UI config's keyboard light: off, on, while typing
    uint8_t uiBrightness;      // MeshDog's own: the backlight level
};

enum class FK : uint8_t {
    Bool,
    NotBool, // stored inverted, e.g. disable_triple_click shown as "triple click"
    Bit,     // one bit (hi) of an integer
    Int,
    Enum,
    Float,
    Deg, // int32 in 1e-7 degrees
    Text,
    Ip, // IPv4 in an uint32, first octet in the low byte
    Psk,
    Info,        // read-only line from the backend (hi = id)
    Action,      // hi = id
    Link,        // hi = page
    ChannelLink, // hi = channel index
};

using Visible = bool (*)(const Staged &, int chan);

struct Field {
    const char *label;
    FK kind;
    uint16_t off = 0;
    uint8_t size = 0;
    int64_t lo = 0, hi = 0; // limits, bit mask, max bytes, or id
    const Choice *choices = nullptr;
    uint8_t nChoices = 0;
    const char *hint = nullptr; // unit, or what 0 means
    Visible visible = nullptr;
    uint16_t has = 0xFFFF; // offset of the has_ flag to set when written
    bool perChannel = false;
    bool zeroOk = false;  // 0 is allowed even below lo (it means "default" or "off")
    bool confirm = false; // actions that ask first

    constexpr Field note(const char *h) const
    {
        Field f = *this;
        f.hint = h;
        return f;
    }
    constexpr Field when(Visible v) const
    {
        Field f = *this;
        f.visible = v;
        return f;
    }
    constexpr Field hasFlag(size_t o) const
    {
        Field f = *this;
        f.has = (uint16_t)o;
        return f;
    }
    constexpr Field zero() const
    {
        Field f = *this;
        f.zeroOk = true;
        return f;
    }
    constexpr Field required() const // text that cannot be left blank
    {
        Field f = *this;
        f.lo = 1;
        return f;
    }
    constexpr Field ask() const
    {
        Field f = *this;
        f.confirm = true;
        return f;
    }
    constexpr Field channel() const
    {
        Field f = *this;
        f.perChannel = true;
        return f;
    }
};

struct Page {
    const char *title;
    const Field *fields;
    uint8_t count;
};

// Actions and read-only lines the backend provides.
enum ActionId : int {
    ACT_SAVE = 1,
    ACT_REBOOT,
    ACT_SHUTDOWN,
    ACT_NODEDB_RESET,
    ACT_BACKUP,
    ACT_RESTORE,
    ACT_REMOVE_BACKUP,
    ACT_FACTORY_CONFIG,
    ACT_FACTORY_DEVICE,
    ACT_SD_BACKUP,
    ACT_SD_RESTORE,
    ACT_SD_EXPORT,
    ACT_WIFI_UPDATE,
    ACT_WIFI_CHECK,
    ACT_NFC_JOIN,
};
enum InfoId : int {
    INFO_FIRMWARE = 1,
    INFO_HARDWARE,
    INFO_NODE_ID,
    INFO_UPTIME,
    INFO_BATTERY,
    INFO_CHANNEL_UTIL,
    INFO_AIR_UTIL,
    INFO_NODES,
    INFO_PUBLIC_KEY,
    INFO_ADMIN_KEYS,
    INFO_STORAGE,
    INFO_MANAGED,
    INFO_SIGNAL,
    INFO_DIAG_FPS,
    INFO_DIAG_DRAW,
    INFO_DIAG_BUS,
    INFO_DIAG_DATA,
    INFO_DIAG_RAM,
    INFO_DIAG_PSRAM,
    INFO_DIAG_STACK,
    INFO_DIAG_SAVES,
    INFO_UPDATE_STATUS,
    INFO_DIAG_RADIO,
    INFO_DIAG_CLOCKS,
    INFO_DIAG_BATTERY,
    INFO_DIAG_BATTERY_HEALTH,
    INFO_BT_NAME,
    INFO_WIFI_IP,
};

class SettingsBackend
{
  public:
    virtual ~SettingsBackend() = default;
    virtual void load(Staged &out) = 0;
    // Sends what differs. Returns true if the device restarts to apply it. Sets msg on failure.
    virtual bool apply(const Staged &live, const Staged &staged, char *msg, size_t n) = 0;
    virtual void action(int id) = 0;
    // What the last action did, for actions that can say (an SD card missing, say); nullptr: just "sent"
    virtual const char *actionNote() { return nullptr; }
    virtual void info(int id, char *buf, size_t n) = 0;
    virtual void randomBytes(uint8_t *buf, size_t n) = 0;
};

class Settings
{
  public:
    explicit Settings(SettingsBackend &backend);
    ~Settings();

    void open();                             // called each time the settings screen is entered
    void refreshIfClean();                   // re-read the device's settings, unless edits are waiting
    bool input(Key k, char c, uint32_t now); // false: leave the settings screen
    void draw(lgfx::LGFXBase &g, uint32_t now);
    int changes() const; // counted once after each edit, not on every frame
    bool animating(uint32_t now) const { return _mode == Mode::Edit || _notice.active(now); }

    // Checks every field against the structures it edits. False, with a reason, if one is wrong.
    static bool checkTables(char *err, size_t n);

    // For tests
    int depth() const { return _depth; }
    int page() const { return _stack[_depth].page; }
    const Staged &staged() const { return *_staged; }
    const Staged &live() const { return *_live; }
    bool editing() const { return _mode != Mode::Browse; }
    int rowCount() const { return _rowCount; }
    int index() const { return _stack[_depth].index; }
    const char *notice() const { return _notice.text; }

  private:
    enum class Mode : uint8_t { Browse, Pick, Edit, Confirm };
    enum class PickFor : uint8_t { Field, Exit };
    struct Level {
        uint8_t page;
        int8_t chan;
        int16_t index;
        int16_t top;
    };

    void rebuild();
    const Field &field(int row) const;
    void activate(uint32_t now);
    void back();
    void push(int page, int chan);
    void startEdit(const Field &f);
    void commitEdit(uint32_t now);
    void pickChoice(uint32_t now);
    bool save(uint32_t now); // false if nothing was sent
    bool offered(const Field &f, int32_t value) const;
    bool rowVisible(const Field &f, int chan) const;
    void value(const Field &f, int chan, char *buf, size_t n) const;
    bool changed(const Field &f, int chan) const;
    void sayRefused(const Field *first, int chan, int count, uint32_t now);

    SettingsBackend &_backend;
    Staged _copies[4]; // what the device has, what is being edited, and two for saving
    Staged *_live;
    Staged *_staged;
    Level _stack[4];
    int _depth = 0;
    int16_t _rows[64];
    int _rowCount = 0;
    Mode _mode = Mode::Browse;

    PickFor _pickFor = PickFor::Field;
    const Choice *_pick = nullptr;
    Choice _pickBuf[48];
    int _pickCount = 0;
    int _pickIndex = 0;
    int _pickTop = 0;

    char _edit[232];
    const Field *_editField = nullptr;
    const Field *_confirmField = nullptr;
    Notice _notice;
    mutable int _changes = -1; // cached count; -1 = count again
    bool _restarting = false;
    bool _refused = false; // the last save came back with a value the firmware did not take as entered
};

} // namespace pagerui
