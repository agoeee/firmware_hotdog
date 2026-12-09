// Settings for MeshDog, applied as local admin messages: the firmware validates, saves and restarts
// exactly as it does for a phone, so nothing here writes config directly.
#include "configuration.h"

#if defined(PAGER_UI)
#include "Channels.h"
#include "FSCommon.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PagerAdmin.h"
#include "PagerChatBackend.h"
#include "PagerTheme.h"
#include "PagerNfc.h"
#include "PagerOta.h"
#include "PagerSd.h"
#include "PagerUi.h"
#include "Power.h"
#include "input/cardKbI2cImpl.h"
#include "PowerStatus.h"
#include "SPILock.h"
#include "SafeFile.h"
#include "airtime.h"
#include "mesh/RadioLibInterface.h"
#include "gps/RTC.h"
#include "main.h"
#include "mesh-pb-constants.h"
#include <esp_random.h>
#if HAS_WIFI
#include <WiFi.h>
#endif
#include <string.h>

#if !MESHTASTIC_EXCLUDE_EXTERNALNOTIFICATION
#include "meshtastic/rtttl.pb.h"
extern meshtastic_RTTTLConfig rtttlConfig;
#endif

namespace
{
using pagerui::Staged;

void base64(const uint8_t *in, size_t len, char *out, size_t n)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < len && o + 5 < n; i += 3) {
        const uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < len ? in[i + 1] << 8 : 0) | (i + 2 < len ? in[i + 2] : 0);
        out[o++] = abc[(v >> 18) & 63];
        out[o++] = abc[(v >> 12) & 63];
        out[o++] = i + 1 < len ? abc[(v >> 6) & 63] : '=';
        out[o++] = i + 2 < len ? abc[v & 63] : '=';
    }
    out[o] = 0;
}

class FirmwareSettings : public pagerui::SettingsBackend
{
  public:
    void load(Staged &out) override
    {
        memset(&out, 0, sizeof(out));
        memcpy(&out.config, &config, sizeof(config));
        memcpy(&out.module, &moduleConfig, sizeof(moduleConfig));
        memcpy(&out.owner, &owner, sizeof(owner));
        for (int i = 0; i < pagerui::CHANNELS && i < (int)channels.getNumChannels(); i++)
            out.channel[i] = channels.getByIndex(i);
#if !MESHTASTIC_EXCLUDE_EXTERNALNOTIFICATION
        strncpy(out.ringtone, rtttlConfig.ringtone, sizeof(out.ringtone) - 1);
#endif
        out.fixed.has_latitude_i = out.fixed.has_longitude_i = out.fixed.has_altitude = true;
        out.fixed.latitude_i = localPosition.latitude_i;
        out.fixed.longitude_i = localPosition.longitude_i;
        out.fixed.altitude = localPosition.altitude;
        out.uiTheme = (uint8_t)pagerui::themeId();
        out.uiLargeText = pagerui::largeText ? 1 : 0;
        out.uiKeyboardLight = (uint8_t)uiconfig.keyboard_backlight;
    }

    bool apply(const Staged &live, const Staged &st, char *msg, size_t n) override
    {
        if (live.uiTheme != st.uiTheme) // ours alone: no admin message, no restart
            pagerStoreTheme(st.uiTheme);
        if (live.uiLargeText != st.uiLargeText)
            pagerStoreLargeText(st.uiLargeText != 0);
        if (live.uiKeyboardLight != st.uiKeyboardLight) { // kept where Alt+Space keeps it
            uiconfig.keyboard_backlight = (meshtastic_DeviceUIConfig_KeyboardBacklightMode)st.uiKeyboardLight;
            nodeDB->saveProto("/prefs/uiconfig.proto", meshtastic_DeviceUIConfig_size, &meshtastic_DeviceUIConfig_msg, &uiconfig);
            if (cardKbI2cImpl)
                cardKbI2cImpl->toggleBacklight(true); // the screen is on: show the new mode now
        }
        // Check everything encodes first, so a failure never leaves half the changes applied
        if (!send(live, st, false, msg, n))
            return false;
        // No edit transaction: its commit always restarts. Each change is applied on its own and the
        // firmware schedules a restart only for those that need one (LoRa and status, for two, apply live).
        const uint32_t before = rebootAtMsec;
        send(live, st, true, msg, n);
        return rebootAtMsec != 0 && rebootAtMsec != before;
    }

    const char *actionNote() override { return _note[0] ? _note : nullptr; }

    void action(int id) override
    {
        _note[0] = 0;
        // The SD card's own: done here, without an admin message (restore then restores the copy it made)
        if (id == pagerui::ACT_SD_BACKUP) {
            pagerSdBackup(_note, sizeof(_note));
            return;
        }
        if (id == pagerui::ACT_NFC_JOIN) {
            pagerNfcStart(_note, sizeof(_note));
            return;
        }
        if (id == pagerui::ACT_WIFI_UPDATE || id == pagerui::ACT_WIFI_CHECK) {
            pagerOtaStart(_note, sizeof(_note), id == pagerui::ACT_WIFI_CHECK);
            return;
        }
        if (id == pagerui::ACT_SD_EXPORT) {
            pagerSdExportChats(_note, sizeof(_note));
            return;
        }
        if (id == pagerui::ACT_SD_RESTORE) {
            if (!pagerSdRestore(_note, sizeof(_note)))
                return;
            id = pagerui::ACT_RESTORE;
        }
        meshtastic_AdminMessage &m = message();
        switch (id) {
        case pagerui::ACT_REBOOT:
            m.which_payload_variant = meshtastic_AdminMessage_reboot_seconds_tag;
            m.reboot_seconds = 2;
            break;
        case pagerui::ACT_SHUTDOWN:
            m.which_payload_variant = meshtastic_AdminMessage_shutdown_seconds_tag;
            m.shutdown_seconds = 2;
            break;
        case pagerui::ACT_NODEDB_RESET:
            m.which_payload_variant = meshtastic_AdminMessage_nodedb_reset_tag;
            m.nodedb_reset = true; // keep favourites
            break;
        case pagerui::ACT_BACKUP:
            m.which_payload_variant = meshtastic_AdminMessage_backup_preferences_tag;
            m.backup_preferences = meshtastic_AdminMessage_BackupLocation_FLASH;
            break;
        case pagerui::ACT_RESTORE:
            m.which_payload_variant = meshtastic_AdminMessage_restore_preferences_tag;
            m.restore_preferences = meshtastic_AdminMessage_BackupLocation_FLASH;
            break;
        case pagerui::ACT_REMOVE_BACKUP:
            m.which_payload_variant = meshtastic_AdminMessage_remove_backup_preferences_tag;
            m.remove_backup_preferences = meshtastic_AdminMessage_BackupLocation_FLASH;
            break;
        case pagerui::ACT_FACTORY_CONFIG:
            m.which_payload_variant = meshtastic_AdminMessage_factory_reset_config_tag;
            m.factory_reset_config = 1;
            break;
        case pagerui::ACT_FACTORY_DEVICE:
            m.which_payload_variant = meshtastic_AdminMessage_factory_reset_device_tag;
            m.factory_reset_device = 1;
            break;
        default:
            return;
        }
        deliver(m, true);
    }

    void info(int id, char *buf, size_t n) override
    {
        buf[0] = 0;
        switch (id) {
        case pagerui::INFO_FIRMWARE:
            snprintf(buf, n, "%s", optstr(APP_VERSION_SHORT));
            break;
        case pagerui::INFO_HARDWARE:
            snprintf(buf, n, "LilyGo T-LoRa Pager");
            break;
        case pagerui::INFO_NODE_ID:
            snprintf(buf, n, "!%08x", (unsigned)nodeDB->getNodeNum());
            break;
        case pagerui::INFO_WIFI_IP: // live, so you can watch it connect
#if HAS_WIFI
            if (!config.network.wifi_enabled || !config.network.wifi_ssid[0])
                snprintf(buf, n, "no network set");
            else if (WiFi.status() == WL_CONNECTED)
                snprintf(buf, n, "%s  %d dBm", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
            else
                snprintf(buf, n, "connecting...");
#else
            snprintf(buf, n, "no WiFi");
#endif
            break;
        case pagerui::INFO_BT_NAME: // what phones see; follows the short name
            snprintf(buf, n, "%s", getDeviceName());
            break;
        case pagerui::INFO_UPTIME: {
            const uint32_t s = millis() / 1000;
            if (s >= 86400)
                snprintf(buf, n, "%u d %u h", (unsigned)(s / 86400), (unsigned)(s % 86400 / 3600));
            else
                snprintf(buf, n, "%u h %u min", (unsigned)(s / 3600), (unsigned)(s % 3600 / 60));
            break;
        }
        case pagerui::INFO_BATTERY:
            if (powerStatus && powerStatus->getHasBattery())
                snprintf(buf, n, "%u%%  %.2f V%s", powerStatus->getBatteryChargePercent(),
                         powerStatus->getBatteryVoltageMv() / 1000.0, powerStatus->getIsCharging() ? "  charging" : "");
            else
                snprintf(buf, n, "no battery");
            break;
        case pagerui::INFO_CHANNEL_UTIL:
            snprintf(buf, n, "%.1f%%", airTime ? airTime->channelUtilizationPercent() : 0.0f);
            break;
        case pagerui::INFO_AIR_UTIL:
            snprintf(buf, n, "%.1f%%", airTime ? airTime->utilizationTXPercent() : 0.0f);
            break;
        case pagerui::INFO_NODES:
            snprintf(buf, n, "%u known, %u online", (unsigned)nodeDB->getNumMeshNodes(),
                     (unsigned)nodeDB->getNumOnlineMeshNodes());
            break;
        case pagerui::INFO_PUBLIC_KEY:
            if (config.security.public_key.size)
                base64(config.security.public_key.bytes, config.security.public_key.size, buf, n);
            else
                snprintf(buf, n, "none");
            break;
        case pagerui::INFO_ADMIN_KEYS:
            snprintf(buf, n, "%u set", (unsigned)config.security.admin_key_count);
            break;
        case pagerui::INFO_SIGNAL: {
            float snr;
            int rssi;
            const int bars = pagerSignalBars(&snr, &rssi);
            if (bars < 0)
                snprintf(buf, n, "nothing heard lately");
            else
                snprintf(buf, n, "%d of 4  SNR %.1f dB  RSSI %d dBm", bars, snr, rssi);
            break;
        }
        case pagerui::INFO_DIAG_FPS:
            snprintf(buf, n, "%u per second", (unsigned)pagerStats.fps);
            break;
        case pagerui::INFO_DIAG_DRAW:
            snprintf(buf, n, "%.1f ms average, %.1f ms worst", pagerStats.drawAvgUs / 1000.0, pagerStats.drawMaxUs / 1000.0);
            break;
        case pagerui::INFO_DIAG_BUS:
            snprintf(buf, n, "%u ms per second (%u%%)", (unsigned)pagerStats.busMsPerSec,
                     (unsigned)(pagerStats.busMsPerSec / 10));
            break;
        case pagerui::INFO_DIAG_DATA:
            snprintf(buf, n, "%u KB per second", (unsigned)(pagerStats.bytesPerSec / 1024));
            break;
        case pagerui::INFO_DIAG_RAM:
            snprintf(buf, n, "%u KB (lowest %u KB)", (unsigned)(pagerStats.freeRam / 1024),
                     (unsigned)(pagerStats.minFreeRam / 1024));
            break;
        case pagerui::INFO_DIAG_PSRAM:
            snprintf(buf, n, "%u KB", (unsigned)(pagerStats.freePsram / 1024));
            break;
        case pagerui::INFO_DIAG_STACK:
            snprintf(buf, n, "%u bytes at the lowest", (unsigned)pagerStats.stackLeft);
            break;
        case pagerui::INFO_DIAG_RADIO: // packets the radio decoded, failed checks, sent
            if (RadioLibInterface::instance)
                snprintf(buf, n, "rx %lu  bad %lu  tx %lu", (unsigned long)RadioLibInterface::instance->rxGood,
                         (unsigned long)RadioLibInterface::instance->rxBad,
                         (unsigned long)RadioLibInterface::instance->txGood);
            else
                snprintf(buf, n, "radio not running");
            break;
        case pagerui::INFO_DIAG_AIR: // how busy the channel is, and our own share of the hour
            if (airTime)
                snprintf(buf, n, "channel %.0f%%  ours %.1f%%", airTime->channelUtilizationPercent(),
                         airTime->utilizationTXPercent());
            break;
        case pagerui::INFO_DIAG_CLOCKS: // CPU now (80 MHz only with the screen dark), panel write clock
            snprintf(buf, n, "CPU %u MHz, panel %u MHz", (unsigned)getCpuFrequencyMhz(), (unsigned)pagerPanelMhz());
            break;
        case pagerui::INFO_DIAG_BATTERY: // live draw from the fuel gauge: what the current settings cost
        case pagerui::INFO_DIAG_BATTERY_HEALTH: {
            PowerGauge g;
            if (!powerReadGauge(g)) {
                snprintf(buf, n, "no fuel gauge");
            } else if (id == pagerui::INFO_DIAG_BATTERY_HEALTH) {
                snprintf(buf, n, "%u of %u mAh, health %u%%", (unsigned)g.remainingMah, (unsigned)g.fullMah, (unsigned)g.health);
            } else if (g.milliamps < 0 && g.minutesToEmpty != 0xFFFF) {
                snprintf(buf, n, "using %d mA, %u h %u min left", -g.milliamps, (unsigned)(g.minutesToEmpty / 60),
                         (unsigned)(g.minutesToEmpty % 60));
            } else if (g.milliamps > 0 && g.minutesToFull != 0xFFFF) {
                snprintf(buf, n, "charging %d mA, full in %u h %u min", g.milliamps, (unsigned)(g.minutesToFull / 60),
                         (unsigned)(g.minutesToFull % 60));
            } else {
                snprintf(buf, n, "%d mA", g.milliamps);
            }
            break;
        }
        case pagerui::INFO_UPDATE_STATUS:
            pagerOtaDescribe(buf, n);
            break;
        case pagerui::INFO_DIAG_SAVES:
            snprintf(buf, n, "%u chat history writes since start", (unsigned)pagerChatSaves());
            break;
        case pagerui::INFO_MANAGED:
            snprintf(buf, n, "%s", config.security.is_managed ? "yes - settings locked here" : "no");
            break;
        case pagerui::INFO_STORAGE:
            snprintf(buf, n, "%u of %u KB used", (unsigned)(FSCom.usedBytes() / 1024), (unsigned)(FSCom.totalBytes() / 1024));
            break;
        }
    }

    void randomBytes(uint8_t *buf, size_t n) override { esp_fill_random(buf, n); }

    static bool send(const meshtastic_AdminMessage &m) { return deliver(m, true); }

  private:
    char _note[64] = "";
    // Static: these are large, and the admin handlers below this call are already heavy on the stack
    static meshtastic_AdminMessage &message()
    {
        static meshtastic_AdminMessage m;
        memset(&m, 0, sizeof(m));
        return m;
    }

    // Encodes m and, when sending, hands it to the firmware as if a phone sent it to this node
    static bool deliver(const meshtastic_AdminMessage &m, bool really)
    {
        static meshtastic_MeshPacket p;
        memset(&p, 0, sizeof(p));
        p.which_payload_variant = meshtastic_MeshPacket_decoded_tag;
        p.decoded.portnum = meshtastic_PortNum_ADMIN_APP;
        p.decoded.payload.size =
            pb_encode_to_bytes(p.decoded.payload.bytes, sizeof(p.decoded.payload.bytes), &meshtastic_AdminMessage_msg, &m);
        if (!p.decoded.payload.size)
            return false;
        if (really) {
            p.to = nodeDB->getNodeNum();
            service->handleToRadio(p);
        }
        return true;
    }

    // False, with msg set, if a change cannot be sent.
    bool send(const Staged &live, const Staged &st, bool really, char *msg, size_t n)
    {
#define CHANGED(m) (memcmp(&live.m, &st.m, sizeof(st.m)) != 0)
        meshtastic_AdminMessage *m;
        auto out = [&](const char *what) {
            if (deliver(*m, really))
                return true;
            snprintf(msg, n, "%s: too long to send", what);
            return false;
        };

        if (CHANGED(owner)) {
            m = &message();
            m->which_payload_variant = meshtastic_AdminMessage_set_owner_tag;
            m->set_owner = st.owner;
            if (!out("user"))
                return false;
        }
        for (int i = 0; i < pagerui::CHANNELS; i++) {
            if (!CHANGED(channel[i]))
                continue;
            m = &message();
            m->which_payload_variant = meshtastic_AdminMessage_set_channel_tag;
            m->set_channel = st.channel[i];
            m->set_channel.index = i;
            m->set_channel.has_settings = true;
            if (!out("channel"))
                return false;
        }

#define CONFIG(section, tag)                                                                                                     \
    if (CHANGED(config.section)) {                                                                                               \
        m = &message();                                                                                                          \
        m->which_payload_variant = meshtastic_AdminMessage_set_config_tag;                                                       \
        m->set_config.which_payload_variant = tag;                                                                               \
        m->set_config.payload_variant.section = st.config.section;                                                               \
        if (!out(#section))                                                                                                      \
            return false;                                                                                                        \
    }
        CONFIG(device, meshtastic_Config_device_tag)
        CONFIG(position, meshtastic_Config_position_tag)
        CONFIG(power, meshtastic_Config_power_tag)
        CONFIG(network, meshtastic_Config_network_tag)
        CONFIG(display, meshtastic_Config_display_tag)
        CONFIG(lora, meshtastic_Config_lora_tag)
        CONFIG(bluetooth, meshtastic_Config_bluetooth_tag)
        CONFIG(security, meshtastic_Config_security_tag)

#define MODULE(section, tag)                                                                                                     \
    if (CHANGED(module.section)) {                                                                                               \
        m = &message();                                                                                                          \
        m->which_payload_variant = meshtastic_AdminMessage_set_module_config_tag;                                                \
        m->set_module_config.which_payload_variant = tag;                                                                        \
        m->set_module_config.payload_variant.section = st.module.section;                                                        \
        if (!out(#section))                                                                                                      \
            return false;                                                                                                        \
    }
        MODULE(mqtt, meshtastic_ModuleConfig_mqtt_tag)
        MODULE(serial, meshtastic_ModuleConfig_serial_tag)
        MODULE(external_notification, meshtastic_ModuleConfig_external_notification_tag)
        MODULE(store_forward, meshtastic_ModuleConfig_store_forward_tag)
        MODULE(range_test, meshtastic_ModuleConfig_range_test_tag)
        MODULE(telemetry, meshtastic_ModuleConfig_telemetry_tag)
        MODULE(canned_message, meshtastic_ModuleConfig_canned_message_tag)
        MODULE(audio, meshtastic_ModuleConfig_audio_tag)
        MODULE(remote_hardware, meshtastic_ModuleConfig_remote_hardware_tag)
        MODULE(neighbor_info, meshtastic_ModuleConfig_neighbor_info_tag)
        MODULE(ambient_lighting, meshtastic_ModuleConfig_ambient_lighting_tag)
        MODULE(detection_sensor, meshtastic_ModuleConfig_detection_sensor_tag)
        MODULE(paxcounter, meshtastic_ModuleConfig_paxcounter_tag)
        MODULE(statusmessage, meshtastic_ModuleConfig_statusmessage_tag)
        MODULE(traffic_management, meshtastic_ModuleConfig_traffic_management_tag)
        MODULE(tak, meshtastic_ModuleConfig_tak_tag)
        MODULE(mesh_beacon, meshtastic_ModuleConfig_mesh_beacon_tag)

#if !MESHTASTIC_EXCLUDE_EXTERNALNOTIFICATION
        if (strcmp(live.ringtone, st.ringtone) != 0) {
            m = &message();
            m->which_payload_variant = meshtastic_AdminMessage_set_ringtone_message_tag;
            strncpy(m->set_ringtone_message, st.ringtone, sizeof(m->set_ringtone_message) - 1);
            if (!out("ringtone"))
                return false;
        }
#endif

        const bool fixedNow = st.config.position.fixed_position, fixedBefore = live.config.position.fixed_position;
        if (fixedNow && (!fixedBefore || CHANGED(fixed))) {
            m = &message();
            m->which_payload_variant = meshtastic_AdminMessage_set_fixed_position_tag;
            m->set_fixed_position = st.fixed;
            m->set_fixed_position.time = getValidTime(RTCQualityNone);
            if (!out("position"))
                return false;
        } else if (!fixedNow && fixedBefore) {
            m = &message();
            m->which_payload_variant = meshtastic_AdminMessage_remove_fixed_position_tag;
            m->remove_fixed_position = true;
            if (!out("position"))
                return false;
        }

        return true;
#undef CHANGED
#undef CONFIG
#undef MODULE
    }
};

} // namespace

namespace
{
const char *const UI_FILE = "/prefs/meshdog_ui.bin";
constexpr uint8_t UI_MAGIC = 0x4D; // 'M'
} // namespace

namespace
{
uint8_t savedBrightness = BRIGHTNESS_DEFAULT;

// [magic, theme, brightness, large text]; older files are shorter and the rest keep their defaults
void storeUi()
{
    const uint8_t b[4] = {UI_MAGIC, (uint8_t)pagerui::themeId(), savedBrightness, (uint8_t)(pagerui::largeText ? 1 : 0)};
    SafeFile f(UI_FILE, true);
    f.write(b, sizeof(b));
    f.close();
}
} // namespace

void pagerLoadTheme()
{
    uint8_t b[4] = {0, 0, 0, 0};
    size_t got = 0;
    {
        concurrency::LockGuard g(spiLock);
        File f = FSCom.exists(UI_FILE) ? FSCom.open(UI_FILE, FILE_O_READ) : File();
        if (f) {
            got = f.read(b, sizeof(b));
            f.close();
        }
    }
    const bool ok = got >= 2 && b[0] == UI_MAGIC;
    pagerui::setTheme(ok ? b[1] : pagerui::THEME_HOTDOG);
    if (ok && got >= 3 && b[2] >= 16)
        savedBrightness = b[2];
    pagerui::largeText = ok && got >= 4 && b[3] == 1;
}

void pagerStoreTheme(int id)
{
    pagerui::setTheme(id);
    storeUi();
}

uint8_t pagerBrightness()
{
    return savedBrightness;
}

void pagerStoreLargeText(bool on)
{
    pagerui::largeText = on;
    storeUi();
}

void pagerStoreBrightness(uint8_t level)
{
    savedBrightness = level;
    storeUi();
}

bool pagerSendAdmin(const meshtastic_AdminMessage &m)
{
    return FirmwareSettings::send(m);
}

pagerui::SettingsBackend &pagerSettingsBackend()
{
    static FirmwareSettings backend;
    return backend;
}
#endif
