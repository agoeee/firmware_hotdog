#if defined(PAGER_UI)
#include "PagerSettings.h"
#include "PagerSettingsChoices.h"
#include "PagerTheme.h"
#include "PagerUiDraw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pagerui
{
bool wifiOnline = false;

namespace
{
int pickRows()
{
    return largeText ? 5 : 7;
}

enum PageId : uint8_t {
    P_ROOT,
    P_USER,
    P_LORA,
    P_CHANNELS,
    P_CHANNEL,
    P_DEVICE,
    P_POSITION,
    P_POWER,
    P_DISPLAY,
    P_BLUETOOTH,
    P_NETWORK,
    P_SECURITY,
    P_MODULES,
    P_MQTT,
    P_SERIAL,
    P_EXTNOTIF,
    P_STOREFORWARD,
    P_RANGETEST,
    P_TELEMETRY,
    P_CANNED,
    P_AUDIO,
    P_REMOTEHW,
    P_NEIGHBOR,
    P_AMBIENT,
    P_DETECTION,
    P_PAX,
    P_TRAFFIC,
    P_TAK,
    P_BEACON,
    P_MAINT,
    P_ABOUT,
    P_DIAG,
    P_UPDATE,
    P_COUNT
};

const char SECRET[] = "hidden";
constexpr int64_t U32 = 4294967295LL;

template <size_t N> constexpr uint8_t count(const Choice (&)[N])
{
    return (uint8_t)N;
}

#define S_OFF(m) ((uint16_t)offsetof(Staged, m))
#define S_SZ(m) ((uint8_t)sizeof(((Staged *)nullptr)->m))
#define F_BOOL(l, m)                                                                                                             \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Bool, S_OFF(m), S_SZ(m)                                                                                           \
    }
#define F_NOTBOOL(l, m)                                                                                                          \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::NotBool, S_OFF(m), S_SZ(m)                                                                                        \
    }
#define F_BIT(l, m, mask)                                                                                                        \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Bit, S_OFF(m), S_SZ(m), 0, mask                                                                                   \
    }
#define F_INT(l, m, lo, hi)                                                                                                      \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Int, S_OFF(m), S_SZ(m), lo, hi                                                                                    \
    }
#define F_ENUM(l, m, t)                                                                                                          \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Enum, S_OFF(m), S_SZ(m), 0, 0, t, count(t)                                                                        \
    }
#define F_FLOAT(l, m, lo, hi)                                                                                                    \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Float, S_OFF(m), S_SZ(m), lo, hi                                                                                  \
    }
#define F_DEG(l, m, lim)                                                                                                         \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Deg, S_OFF(m), S_SZ(m), -lim, lim                                                                                 \
    }
#define F_TEXT(l, m, max)                                                                                                        \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Text, S_OFF(m), S_SZ(m), 0, max                                                                                   \
    }
#define F_IP(l, m)                                                                                                               \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Ip, S_OFF(m), S_SZ(m)                                                                                             \
    }
#define F_PSK(l, m)                                                                                                              \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Psk, S_OFF(m), S_SZ(m)                                                                                            \
    }
#define F_INFO(l, id)                                                                                                            \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Info, 0, 0, 0, id                                                                                                 \
    }
#define F_ACT(l, id)                                                                                                             \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Action, 0, 0, 0, id                                                                                               \
    }
#define F_LINK(l, p)                                                                                                             \
    Field                                                                                                                        \
    {                                                                                                                            \
        l, FK::Link, 0, 0, 0, p                                                                                                  \
    }
#define F_CH(i)                                                                                                                  \
    Field                                                                                                                        \
    {                                                                                                                            \
        nullptr, FK::ChannelLink, 0, 0, 0, i                                                                                     \
    }

// Approximate radius for each position precision, as the apps show it.
constexpr Choice C_PRECISION[] = {{0, "Off"},      {32, "Precise"}, {19, "~45 m"},    {18, "~90 m"},
                                  {17, "~180 m"},  {16, "~365 m"},  {15, "~730 m"},   {14, "~1.5 km"},
                                  {13, "~2.9 km"}, {12, "~5.8 km"}, {11, "~11.7 km"}, {10, "~23.3 km"}};
constexpr Choice C_THEME[] = {{THEME_HOTDOG, "Hot dog"}, {THEME_MAMBA, "Black mamba"}, {THEME_WUBB, "Wubb"}};
constexpr Choice C_TEXT_SIZE[] = {{0, "Normal"}, {1, "Large"}};
constexpr Choice C_KEYBOARD_LIGHT[] = {{0, "Off"}, {1, "On"}, {2, "While typing"}};
constexpr Choice C_BRIGHTNESS[] = {{40, "Low"}, {100, "Medium"}, {180, "High"}, {255, "Full"}};
constexpr Choice C_SECONDARY_ROLE[] = {{0, "Disabled"}, {2, "Secondary"}};
constexpr int PSK_NEW_128 = 100, PSK_NEW_256 = 101;
constexpr int PSK_KEEP = -1;
constexpr Choice C_PSK_CHOICES[] = {{PSK_KEEP, "Keep current key"},
                                    {0, "None (no encryption)"},
                                    {1, "Default (public)"},
                                    {PSK_NEW_128, "New random AES-128"},
                                    {PSK_NEW_256, "New random AES-256"}};
constexpr Choice C_EXIT_CHOICES[] = {{0, "Save and apply"}, {1, "Discard changes"}, {2, "Keep editing"}};

// When a row shows: each takes the staged settings and the channel the page is for
#define WHEN(name, expr)                                                                                                         \
    bool name([[maybe_unused]] const Staged &s, [[maybe_unused]] int c)                                                          \
    {                                                                                                                            \
        return (expr);                                                                                                           \
    }
WHEN(loraPreset, s.config.lora.use_preset)
WHEN(loraManual, !s.config.lora.use_preset)
WHEN(btFixed, s.config.bluetooth.mode == meshtastic_Config_BluetoothConfig_PairingMode_FIXED_PIN)
WHEN(wifiOn, s.config.network.wifi_enabled)
WHEN(staticIp,
     s.config.network.wifi_enabled &&s.config.network.address_mode == meshtastic_Config_NetworkConfig_AddressMode_STATIC)
WHEN(gpsOn, s.config.position.gps_mode == meshtastic_Config_PositionConfig_GpsMode_ENABLED)
WHEN(smartOn, s.config.position.position_broadcast_smart_enabled)
WHEN(fixedOn, s.config.position.fixed_position)
WHEN(chanSecondary, c > 0)
WHEN(chanOn, c == 0 || s.channel[c].role != meshtastic_Channel_Role_DISABLED)
WHEN(mqttOn, s.module.mqtt.enabled)
WHEN(mapOn, s.module.mqtt.enabled &&s.module.mqtt.map_reporting_enabled)
WHEN(serialOn, s.module.serial.enabled)
WHEN(extOn, s.module.external_notification.enabled)
WHEN(sfOn, s.module.store_forward.enabled)
WHEN(rangeOn, s.module.range_test.enabled)
WHEN(neighborOn, s.module.neighbor_info.enabled)
WHEN(detectOn, s.module.detection_sensor.enabled)
WHEN(paxOn, s.module.paxcounter.enabled)
WHEN(ambientOn, s.module.ambient_lighting.led_state)
WHEN(beaconBroadcast, s.module.mesh_beacon.flags &meshtastic_ModuleConfig_MeshBeaconConfig_Flags_FLAG_BROADCAST_ENABLED)
WHEN(wifiUp, wifiOnline)
#undef WHEN

const Field F_ROOT[] = {
    F_ACT("Save changes", ACT_SAVE),
    F_ENUM("Theme", uiTheme, C_THEME).note("the look and the mascot"),
    F_ENUM("Text size", uiLargeText, C_TEXT_SIZE).note("bigger text in lists and messages"),
    F_LINK("User", P_USER),
    F_LINK("LoRa radio", P_LORA),
    F_LINK("Channels", P_CHANNELS),
    F_LINK("Device", P_DEVICE),
    F_LINK("Position", P_POSITION),
    F_LINK("Power", P_POWER),
    F_LINK("Display", P_DISPLAY),
    F_LINK("Bluetooth", P_BLUETOOTH),
    F_LINK("Network", P_NETWORK),
    F_LINK("Security", P_SECURITY),
    F_LINK("Modules", P_MODULES),
    F_LINK("Maintenance", P_MAINT),
    F_LINK("About", P_ABOUT),
};

const Field F_USER[] = {
    F_TEXT("Long name", owner.long_name, 24).required().note("1 to 24 bytes"),
    F_TEXT("Short name", owner.short_name, 4).required().note("1 to 4 bytes"),
    F_BOOL("Unmessageable", owner.is_unmessagable).hasFlag(S_OFF(owner.has_is_unmessagable)).note("others cannot DM you"),
    F_BOOL("Licensed (ham)", owner.is_licensed).note("turns off encryption on all channels"),
    F_TEXT("Status", module.statusmessage.node_status, 79).hasFlag(S_OFF(module.has_statusmessage)).note("shown to others"),
    F_INFO("Node ID", INFO_NODE_ID),
};

const Field F_LORA[] = {
    F_ENUM("Region", config.lora.region, C_REGION).note("must match your country"),
    F_BOOL("Use preset", config.lora.use_preset),
    F_ENUM("Preset", config.lora.modem_preset, C_PRESET).when(loraPreset).note("all nodes must use the same"),
    F_INT("Bandwidth", config.lora.bandwidth, 7, 1625).when(loraManual).note("kHz, 31 = 31.25"),
    F_INT("Spreading factor", config.lora.spread_factor, 7, 12).when(loraManual),
    F_INT("Coding rate", config.lora.coding_rate, 5, 8).zero().note("4/x, 0 = preset's own"),
    F_INT("Hop limit", config.lora.hop_limit, 0, 7).note("0 to 7, default 3"),
    F_BOOL("Transmit", config.lora.tx_enabled).note("off: listen only"),
    F_INT("TX power", config.lora.tx_power, -18, 30).note("dBm, 0 = region maximum"),
    F_INT("Frequency slot", config.lora.channel_num, 0, 65535).note("0 = derived from channel name"),
    F_BOOL("Override duty cycle", config.lora.override_duty_cycle).note("only where your licence allows"),
    F_BOOL("RX boosted gain", config.lora.sx126x_rx_boosted_gain),
    F_FLOAT("Override frequency", config.lora.override_frequency, 410, 930).zero().note("MHz, 0 = off"),
    F_BOOL("Ignore MQTT", config.lora.ignore_mqtt).note("drop packets that came via MQTT"),
    F_BOOL("OK to MQTT", config.lora.config_ok_to_mqtt).note("let others upload your packets"),
};

const Field F_CHANNELS_LIST[] = {
    F_CH(0), F_CH(1), F_CH(2),
    F_CH(3), F_CH(4), F_CH(5),
    F_CH(6), F_CH(7), F_ACT("Add channel from NFC tag", ACT_NFC_JOIN).note("hold a tag with a channel link to the pager"),
};

const Field F_CHANNEL_FIELDS[] = {
    F_ENUM("Role", channel[0].role, C_SECONDARY_ROLE).channel().when(chanSecondary),
    F_TEXT("Name", channel[0].settings.name, 11).channel().when(chanOn).note("up to 11 bytes, empty = preset name"),
    F_PSK("Key", channel[0].settings.psk).channel().when(chanOn),
    F_ENUM("Position", channel[0].settings.module_settings.position_precision, C_PRECISION)
        .channel()
        .when(chanOn)
        .hasFlag(S_OFF(channel[0].settings.has_module_settings))
        .note("how precisely your position is shared"),
    F_BOOL("Muted", channel[0].settings.module_settings.is_muted)
        .channel()
        .when(chanOn)
        .hasFlag(S_OFF(channel[0].settings.has_module_settings))
        .note("no alerts for this channel"),
    F_BOOL("MQTT uplink", channel[0].settings.uplink_enabled).channel().when(chanOn),
    F_BOOL("MQTT downlink", channel[0].settings.downlink_enabled).channel().when(chanOn),
};

const Field F_DEVICE[] = {
    F_ENUM("Role", config.device.role, C_ROLE).note("Client suits a handheld"),
    F_ENUM("Rebroadcast", config.device.rebroadcast_mode, C_REBROADCAST),
    F_INT("Node info interval", config.device.node_info_broadcast_secs, 3600, U32).zero().note("s, 0 = 3 h"),
    F_TEXT("Time zone", config.device.tzdef, 64).note("POSIX, e.g. CST6CDT,M3.2.0,M11.1.0"),
    F_ENUM("Buzzer", config.device.buzzer_mode, C_BUZZER),
    F_BOOL("Double tap = button", config.device.double_tap_as_button_press),
    F_NOTBOOL("Triple click ping", config.device.disable_triple_click),
    F_NOTBOOL("LED heartbeat", config.device.led_heartbeat_disabled),
};

const Field F_POSITION[] = {
    F_ENUM("GPS", config.position.gps_mode, C_GPS_MODE),
    F_INT("GPS update interval", config.position.gps_update_interval, 0, U32).when(gpsOn).note("s, 0 = 2 min"),
    F_INT("Broadcast interval", config.position.position_broadcast_secs, 0, U32).note("s, 0 = 15 min"),
    F_BOOL("Smart broadcast", config.position.position_broadcast_smart_enabled).note("send sooner when moving"),
    F_INT("Smart min interval", config.position.broadcast_smart_minimum_interval_secs, 0, U32).when(smartOn).note("s"),
    F_INT("Smart min distance", config.position.broadcast_smart_minimum_distance, 0, U32).when(smartOn).note("m"),
    F_BOOL("Fixed position", config.position.fixed_position).note("use the position below"),
    F_DEG("Latitude", fixed.latitude_i, 90).when(fixedOn).hasFlag(S_OFF(fixed.has_latitude_i)).note("degrees, south negative"),
    F_DEG("Longitude", fixed.longitude_i, 180).when(fixedOn).hasFlag(S_OFF(fixed.has_longitude_i)).note("degrees, west negative"),
    F_INT("Altitude", fixed.altitude, -500, 9000).when(fixedOn).hasFlag(S_OFF(fixed.has_altitude)).note("m"),
    F_BIT("Send altitude", config.position.position_flags, 1),
    F_BIT("Altitude is MSL", config.position.position_flags, 2),
    F_BIT("Send geoidal separation", config.position.position_flags, 4),
    F_BIT("Send DOP", config.position.position_flags, 8),
    F_BIT("Send HDOP and VDOP", config.position.position_flags, 16),
    F_BIT("Send satellites", config.position.position_flags, 32),
    F_BIT("Send sequence number", config.position.position_flags, 64),
    F_BIT("Send timestamp", config.position.position_flags, 128),
    F_BIT("Send heading", config.position.position_flags, 256),
    F_BIT("Send speed", config.position.position_flags, 512),
};

const Field F_POWER[] = {
    F_BOOL("Power saving", config.power.is_power_saving).note("sleeps; not for handhelds with a phone"),
    F_INT("Shutdown on battery", config.power.on_battery_shutdown_after_secs, 0, U32).note("s after power loss, 0 = never"),
    F_FLOAT("ADC multiplier", config.power.adc_multiplier_override, 0, 6).note("battery reading fix, 0 = default"),
    F_INT("Wait for Bluetooth", config.power.wait_bluetooth_secs, 0, U32).note("s, 0 = 60"),
    F_INT("Super deep sleep", config.power.sds_secs, 0, U32).note("s, 0 = 1 year"),
    F_INT("Light sleep", config.power.ls_secs, 0, U32).note("s, 0 = 300"),
    F_INT("Minimum wake", config.power.min_wake_secs, 0, U32).note("s, 0 = 10"),
    F_INT("Battery INA address", config.power.device_battery_ina_address, 0, 127).note("I2C address, 0 = none"),
};

const Field F_DISPLAY[] = {
    F_INT("Screen timeout", config.display.screen_on_secs, 0, U32).note("s, 0 = 10 min"),
    F_BOOL("12-hour clock", config.display.use_12h_clock),
    F_ENUM("Units", config.display.units, C_UNITS),
    F_BOOL("Flip screen", config.display.flip_screen),
    F_BOOL("Long node names", config.display.use_long_node_name),
    F_BOOL("Message bubbles", config.display.enable_message_bubbles),
    F_INT("Carousel interval", config.display.auto_screen_carousel_secs, 0, U32).note("s, 0 = off"),
    F_BOOL("Compass north up", config.display.compass_north_top),
    F_ENUM("Compass orientation", config.display.compass_orientation, C_COMPASS),
    F_BOOL("Bold heading", config.display.heading_bold),
    F_BOOL("Wake on tap or motion", config.display.wake_on_tap_or_motion),
    F_ENUM("Brightness", uiBrightness, C_BRIGHTNESS),
    F_ENUM("Keyboard light", uiKeyboardLight, C_KEYBOARD_LIGHT).note("Alt+Space switches it too"),
    F_ENUM("Display mode", config.display.displaymode, C_DISPLAY_MODE),
    F_ENUM("OLED type", config.display.oled, C_OLED),
};

const Field F_BLUETOOTH[] = {
    F_BOOL("Enabled", config.bluetooth.enabled),
    F_INFO("Name", INFO_BT_NAME).note("pick it in the Meshtastic app"),
    F_ENUM("Pairing", config.bluetooth.mode, C_PAIRING),
    F_INT("Fixed PIN", config.bluetooth.fixed_pin, 100000, 999999).when(btFixed).note("6 digits"),
};

const Field F_NETWORK[] = {
    F_BOOL("WiFi", config.network.wifi_enabled).note("Bluetooth stays on"),
    F_INFO("IP address", INFO_WIFI_IP).when(wifiOn),
    F_TEXT("SSID", config.network.wifi_ssid, 32).when(wifiOn),
    F_TEXT("Password", config.network.wifi_psk, 64).when(wifiOn).note(SECRET),
    F_ENUM("Address", config.network.address_mode, C_ADDRESS_MODE).when(wifiOn),
    F_IP("IP", config.network.ipv4_config.ip).when(staticIp).hasFlag(S_OFF(config.network.has_ipv4_config)),
    F_IP("Gateway", config.network.ipv4_config.gateway).when(staticIp).hasFlag(S_OFF(config.network.has_ipv4_config)),
    F_IP("Subnet", config.network.ipv4_config.subnet).when(staticIp).hasFlag(S_OFF(config.network.has_ipv4_config)),
    F_IP("DNS", config.network.ipv4_config.dns).when(staticIp).hasFlag(S_OFF(config.network.has_ipv4_config)),
    F_TEXT("NTP server", config.network.ntp_server, 32),
    F_TEXT("Syslog server", config.network.rsyslog_server, 32),
    F_BIT("UDP broadcast", config.network.enabled_protocols, 1).note("share packets on the LAN"),
    F_BOOL("IPv6", config.network.ipv6_enabled),
};

const Field F_SECURITY[] = {
    F_INFO("Public key", INFO_PUBLIC_KEY),
    F_INFO("Admin keys", INFO_ADMIN_KEYS),
    F_INFO("Managed by admin", INFO_MANAGED),
    F_BOOL("Serial console", config.security.serial_enabled),
    F_BOOL("Debug log over API", config.security.debug_log_api_enabled),
    F_BOOL("Legacy admin channel", config.security.admin_channel_enabled),
    F_ENUM("Signature policy", config.security.packet_signature_policy, C_SIGNATURE),
};

const Field F_MODULES[] = {
    F_LINK("MQTT", P_MQTT),
    F_LINK("Serial", P_SERIAL),
    F_LINK("External notification", P_EXTNOTIF),
    F_LINK("Store and forward", P_STOREFORWARD),
    F_LINK("Range test", P_RANGETEST),
    F_LINK("Telemetry", P_TELEMETRY),
    F_LINK("Canned messages", P_CANNED),
    F_LINK("Audio", P_AUDIO),
    F_LINK("Remote hardware", P_REMOTEHW),
    F_LINK("Neighbor info", P_NEIGHBOR),
    F_LINK("Ambient lighting", P_AMBIENT),
    F_LINK("Detection sensor", P_DETECTION),
    F_LINK("Paxcounter", P_PAX),
    F_LINK("Traffic management", P_TRAFFIC),
    F_LINK("TAK", P_TAK),
    F_LINK("Mesh beacon", P_BEACON),
};

const Field F_MQTT[] = {
    F_BOOL("Enabled", module.mqtt.enabled).hasFlag(S_OFF(module.has_mqtt)).note("needs WiFi or the phone"),
    F_TEXT("Server", module.mqtt.address, 63).when(mqttOn).note("empty = default server"),
    F_TEXT("Username", module.mqtt.username, 63).when(mqttOn),
    F_TEXT("Password", module.mqtt.password, 31).when(mqttOn).note(SECRET),
    F_BOOL("Encryption", module.mqtt.encryption_enabled).when(mqttOn),
    F_BOOL("JSON", module.mqtt.json_enabled).when(mqttOn),
    F_BOOL("TLS", module.mqtt.tls_enabled).when(mqttOn),
    F_TEXT("Root topic", module.mqtt.root, 31).when(mqttOn),
    F_BOOL("Proxy to phone", module.mqtt.proxy_to_client_enabled).when(mqttOn),
    F_BOOL("Map reporting", module.mqtt.map_reporting_enabled).when(mqttOn),
    F_BOOL("Report location", module.mqtt.map_report_settings.should_report_location)
        .when(mapOn)
        .hasFlag(S_OFF(module.mqtt.has_map_report_settings)),
    F_ENUM("Map precision", module.mqtt.map_report_settings.position_precision, C_PRECISION)
        .when(mapOn)
        .hasFlag(S_OFF(module.mqtt.has_map_report_settings)),
    F_INT("Map interval", module.mqtt.map_report_settings.publish_interval_secs, 0, U32)
        .when(mapOn)
        .hasFlag(S_OFF(module.mqtt.has_map_report_settings))
        .note("s, 0 = default"),
};

const Field F_SERIAL[] = {
    F_BOOL("Enabled", module.serial.enabled).hasFlag(S_OFF(module.has_serial)),
    F_BOOL("Echo", module.serial.echo).when(serialOn),
    F_ENUM("Baud", module.serial.baud, C_SERIAL_BAUD).when(serialOn),
    F_INT("Timeout", module.serial.timeout, 0, U32).when(serialOn).note("ms, 0 = default"),
    F_ENUM("Mode", module.serial.mode, C_SERIAL_MODE).when(serialOn),
    F_BOOL("Override console", module.serial.override_console_serial_port).when(serialOn),
};

const Field F_EXTNOTIF[] = {
    F_BOOL("Enabled", module.external_notification.enabled).hasFlag(S_OFF(module.has_external_notification)),
    F_BOOL("Alert on message", module.external_notification.alert_message).when(extOn),
    F_BOOL("  with buzzer", module.external_notification.alert_message_buzzer).when(extOn),
    F_BOOL("  with vibration", module.external_notification.alert_message_vibra).when(extOn),
    F_BOOL("Alert on bell", module.external_notification.alert_bell).when(extOn),
    F_BOOL("  with buzzer", module.external_notification.alert_bell_buzzer).when(extOn),
    F_BOOL("  with vibration", module.external_notification.alert_bell_vibra).when(extOn),
    F_INT("Output time", module.external_notification.output_ms, 0, U32).when(extOn).note("ms, 0 = 1000"),
    F_BOOL("Active high", module.external_notification.active).when(extOn),
    F_BOOL("Use PWM buzzer", module.external_notification.use_pwm).when(extOn),
    F_BOOL("Use I2S as buzzer", module.external_notification.use_i2s_as_buzzer).when(extOn),
    F_INT("Nag timeout", module.external_notification.nag_timeout, 0, 65535).when(extOn).note("s, 0 = no repeat"),
    F_TEXT("Ringtone", ringtone, 229).required().when(extOn).note("RTTTL"),
};

const Field F_STOREFORWARD[] = {
    F_BOOL("Enabled", module.store_forward.enabled).hasFlag(S_OFF(module.has_store_forward)),
    F_BOOL("Server", module.store_forward.is_server).when(sfOn),
    F_BOOL("Heartbeat", module.store_forward.heartbeat).when(sfOn),
    F_INT("Records", module.store_forward.records, 0, U32).when(sfOn).note("0 = default"),
    F_INT("History max", module.store_forward.history_return_max, 0, U32).when(sfOn).note("0 = default"),
    F_INT("History window", module.store_forward.history_return_window, 0, U32).when(sfOn).note("s, 0 = default"),
};

const Field F_RANGETEST[] = {
    F_BOOL("Enabled", module.range_test.enabled).hasFlag(S_OFF(module.has_range_test)),
    F_INT("Sender interval", module.range_test.sender, 0, U32).when(rangeOn).note("s, 0 = receive only"),
    F_BOOL("Save CSV", module.range_test.save).when(rangeOn),
    F_BOOL("Clear on reboot", module.range_test.clear_on_reboot).when(rangeOn),
};

const Field F_TELEMETRY[] = {
    F_BOOL("Device metrics", module.telemetry.device_telemetry_enabled).hasFlag(S_OFF(module.has_telemetry)),
    F_INT("Device interval", module.telemetry.device_update_interval, 0, U32).note("s, 0 = 30 min"),
    F_BOOL("Environment", module.telemetry.environment_measurement_enabled),
    F_INT("Environment interval", module.telemetry.environment_update_interval, 0, U32).note("s, 0 = 30 min"),
    F_BOOL("Environment on screen", module.telemetry.environment_screen_enabled),
    F_BOOL("Fahrenheit", module.telemetry.environment_display_fahrenheit),
    F_BOOL("Air quality", module.telemetry.air_quality_enabled),
    F_INT("Air quality interval", module.telemetry.air_quality_interval, 0, U32).note("s, 0 = 30 min"),
    F_BOOL("Air quality on screen", module.telemetry.air_quality_screen_enabled),
    F_BOOL("Power", module.telemetry.power_measurement_enabled),
    F_INT("Power interval", module.telemetry.power_update_interval, 0, U32).note("s, 0 = 30 min"),
    F_BOOL("Power on screen", module.telemetry.power_screen_enabled),
    F_BOOL("Health", module.telemetry.health_measurement_enabled),
    F_INT("Health interval", module.telemetry.health_update_interval, 0, U32).note("s, 0 = 30 min"),
    F_BOOL("Health on screen", module.telemetry.health_screen_enabled),
};

const Field F_CANNED[] = {
    F_BOOL("Enabled", module.canned_message.enabled).hasFlag(S_OFF(module.has_canned_message)).note("for the standard screen"),
    F_BOOL("Send bell", module.canned_message.send_bell),
};

const Field F_AUDIO[] = {
    F_BOOL("Codec2", module.audio.codec2_enabled).hasFlag(S_OFF(module.has_audio)),
    F_ENUM("Bitrate", module.audio.bitrate, C_AUDIO_BAUD),
};

const Field F_REMOTEHW[] = {
    F_BOOL("Enabled", module.remote_hardware.enabled).hasFlag(S_OFF(module.has_remote_hardware)),
    F_BOOL("Allow undefined pins", module.remote_hardware.allow_undefined_pin_access),
};

const Field F_NEIGHBOR[] = {
    F_BOOL("Enabled", module.neighbor_info.enabled).hasFlag(S_OFF(module.has_neighbor_info)),
    F_INT("Interval", module.neighbor_info.update_interval, 14400, U32).zero().when(neighborOn).note("s, at least 4 h"),
    F_BOOL("Send over LoRa", module.neighbor_info.transmit_over_lora).when(neighborOn).note("not on the default channel"),
};

const Field F_AMBIENT[] = {
    F_BOOL("LED on", module.ambient_lighting.led_state).hasFlag(S_OFF(module.has_ambient_lighting)),
    F_INT("Current", module.ambient_lighting.current, 0, 255).when(ambientOn).note("mA"),
    F_INT("Red", module.ambient_lighting.red, 0, 255).when(ambientOn),
    F_INT("Green", module.ambient_lighting.green, 0, 255).when(ambientOn),
    F_INT("Blue", module.ambient_lighting.blue, 0, 255).when(ambientOn),
};

const Field F_DETECTION[] = {
    F_BOOL("Enabled", module.detection_sensor.enabled).hasFlag(S_OFF(module.has_detection_sensor)),
    F_TEXT("Name", module.detection_sensor.name, 19).when(detectOn).note("e.g. Motion"),
    F_ENUM("Trigger", module.detection_sensor.detection_trigger_type, C_TRIGGER).when(detectOn),
    F_BOOL("Pull-up", module.detection_sensor.use_pullup).when(detectOn),
    F_INT("Min broadcast", module.detection_sensor.minimum_broadcast_secs, 0, U32).when(detectOn).note("s"),
    F_INT("State broadcast", module.detection_sensor.state_broadcast_secs, 0, U32).when(detectOn).note("s, 0 = only on change"),
    F_BOOL("Send bell", module.detection_sensor.send_bell).when(detectOn),
};

const Field F_PAX[] = {
    F_BOOL("Enabled", module.paxcounter.enabled).hasFlag(S_OFF(module.has_paxcounter)),
    F_INT("Interval", module.paxcounter.paxcounter_update_interval, 0, U32).when(paxOn).note("s, 0 = default"),
    F_INT("WiFi threshold", module.paxcounter.wifi_threshold, -128, 0).when(paxOn).note("dBm"),
    F_INT("BLE threshold", module.paxcounter.ble_threshold, -128, 0).when(paxOn).note("dBm"),
};

const Field F_TRAFFIC[] = {
    F_INT("Position min interval", module.traffic_management.position_min_interval_secs, 0, U32)
        .hasFlag(S_OFF(module.has_traffic_management))
        .note("s, 0 = off"),
    F_INT("Node info reply hops", module.traffic_management.nodeinfo_direct_response_max_hops, 0, 7).note("0 = off"),
    F_INT("Rate limit window", module.traffic_management.rate_limit_window_secs, 0, U32).note("s, 0 = off"),
    F_INT("Rate limit packets", module.traffic_management.rate_limit_max_packets, 0, U32).note("0 = off"),
    F_INT("Unknown packet limit", module.traffic_management.unknown_packet_threshold, 0, U32).note("0 = off"),
};

const Field F_TAK[] = {
    F_ENUM("Team", module.tak.team, C_TEAM).hasFlag(S_OFF(module.has_tak)),
    F_ENUM("Role", module.tak.role, C_TAK_ROLE),
};

const Field F_BEACON[] = {
    F_BIT("Listen", module.mesh_beacon.flags, 1).hasFlag(S_OFF(module.has_mesh_beacon)).note("show beacons from other meshes"),
    F_BIT("Broadcast", module.mesh_beacon.flags, 2).note("advertise this mesh"),
    F_TEXT("Message", module.mesh_beacon.broadcast_message, 60).when(beaconBroadcast),
    F_INT("Interval", module.mesh_beacon.broadcast_interval_secs, 3600, U32).when(beaconBroadcast).note("s, at least 1 h"),
};

const Field F_MAINT[] = {
    F_LINK("Update over WiFi", P_UPDATE).when(wifiUp),
    F_ACT("Back up settings", ACT_BACKUP).ask().note("to internal flash"),
    F_ACT("Restore backup", ACT_RESTORE).ask().note("restarts"),
    F_ACT("Delete backup", ACT_REMOVE_BACKUP).ask(),
    F_ACT("Back up to SD card", ACT_SD_BACKUP).ask().note("settings, channels and keys"),
    F_ACT("Restore from SD card", ACT_SD_RESTORE).ask().note("restarts"),
    F_ACT("Export chats to SD card", ACT_SD_EXPORT).note("as chats.txt"),
    F_ACT("Clear node list", ACT_NODEDB_RESET).ask().note("keeps favourites"),
    F_ACT("Reset settings", ACT_FACTORY_CONFIG).ask().note("keeps keys and node list"),
    F_ACT("Factory reset", ACT_FACTORY_DEVICE).ask().note("erases everything, new keys"),
};

const Field F_UPDATE[] = {
    F_INFO("Status", INFO_UPDATE_STATUS),
    F_ACT("Check for updates", ACT_WIFI_CHECK).note("newest MeshDog release"),
    F_ACT("Download and install update", ACT_WIFI_UPDATE).ask().note("restarts when done"),
};

const Field F_ABOUT[] = {
    F_INFO("Firmware", INFO_FIRMWARE),      F_INFO("Hardware", INFO_HARDWARE), F_INFO("Node ID", INFO_NODE_ID),
    F_INFO("Uptime", INFO_UPTIME),          F_INFO("Battery", INFO_BATTERY),   F_INFO("Channel use", INFO_CHANNEL_UTIL),
    F_INFO("Airtime (1 h)", INFO_AIR_UTIL), F_INFO("Nodes", INFO_NODES),       F_INFO("Signal", INFO_SIGNAL),
    F_INFO("Storage", INFO_STORAGE),        F_LINK("Diagnostics", P_DIAG),     F_ACT("Restart", ACT_REBOOT).ask(),
    F_ACT("Shut down", ACT_SHUTDOWN).ask(),
};

// Measurements for the optimization pass, refreshed each second
const Field F_DIAG[] = {
    F_INFO("Frames", INFO_DIAG_FPS),          F_INFO("Draw time", INFO_DIAG_DRAW),
    F_INFO("Bus time", INFO_DIAG_BUS),        F_INFO("Sent to panel", INFO_DIAG_DATA),
    F_INFO("Free RAM", INFO_DIAG_RAM),        F_INFO("Free PSRAM", INFO_DIAG_PSRAM),
    F_INFO("Stack left", INFO_DIAG_STACK),    F_INFO("Flash saves", INFO_DIAG_SAVES),
    F_INFO("Radio", INFO_DIAG_RADIO),         F_INFO("Clocks", INFO_DIAG_CLOCKS),
    F_INFO("Battery now", INFO_DIAG_BATTERY), F_INFO("Battery capacity", INFO_DIAG_BATTERY_HEALTH),
};

#define S_PAGE(title, arr) {title, arr, (uint8_t)(sizeof(arr) / sizeof(arr[0]))}
const Page PAGES[P_COUNT] = {
    S_PAGE("SETTINGS", F_ROOT),
    S_PAGE("USER", F_USER),
    S_PAGE("LORA RADIO", F_LORA),
    S_PAGE("CHANNELS", F_CHANNELS_LIST),
    S_PAGE("CHANNEL", F_CHANNEL_FIELDS),
    S_PAGE("DEVICE", F_DEVICE),
    S_PAGE("POSITION", F_POSITION),
    S_PAGE("POWER", F_POWER),
    S_PAGE("DISPLAY", F_DISPLAY),
    S_PAGE("BLUETOOTH", F_BLUETOOTH),
    S_PAGE("NETWORK", F_NETWORK),
    S_PAGE("SECURITY", F_SECURITY),
    S_PAGE("MODULES", F_MODULES),
    S_PAGE("MQTT", F_MQTT),
    S_PAGE("SERIAL", F_SERIAL),
    S_PAGE("EXTERNAL NOTIFICATION", F_EXTNOTIF),
    S_PAGE("STORE AND FORWARD", F_STOREFORWARD),
    S_PAGE("RANGE TEST", F_RANGETEST),
    S_PAGE("TELEMETRY", F_TELEMETRY),
    S_PAGE("CANNED MESSAGES", F_CANNED),
    S_PAGE("AUDIO", F_AUDIO),
    S_PAGE("REMOTE HARDWARE", F_REMOTEHW),
    S_PAGE("NEIGHBOR INFO", F_NEIGHBOR),
    S_PAGE("AMBIENT LIGHTING", F_AMBIENT),
    S_PAGE("DETECTION SENSOR", F_DETECTION),
    S_PAGE("PAXCOUNTER", F_PAX),
    S_PAGE("TRAFFIC MANAGEMENT", F_TRAFFIC),
    S_PAGE("TAK", F_TAK),
    S_PAGE("MESH BEACON", F_BEACON),
    S_PAGE("MAINTENANCE", F_MAINT),
    S_PAGE("ABOUT", F_ABOUT),
    S_PAGE("DIAGNOSTICS", F_DIAG),
    S_PAGE("UPDATE OVER WIFI", F_UPDATE),
};

constexpr int LIST_Y = 46;

size_t shift(const Field &f, int chan)
{
    return f.perChannel && chan > 0 ? (size_t)chan * sizeof(meshtastic_Channel) : 0;
}

uint8_t *at(Staged &s, const Field &f, int chan)
{
    return (uint8_t *)&s + f.off + shift(f, chan);
}
const uint8_t *at(const Staged &s, const Field &f, int chan)
{
    return (const uint8_t *)&s + f.off + shift(f, chan);
}

int64_t getInt(const Staged &s, const Field &f, int chan)
{
    const uint8_t *p = at(s, f, chan);
    const bool sign = f.lo < 0 || f.kind == FK::Deg;
    switch (f.size) {
    case 1:
        return sign ? (int64_t)*(const int8_t *)p : (int64_t)*p;
    case 2: {
        uint16_t v;
        memcpy(&v, p, 2);
        return sign ? (int64_t)(int16_t)v : (int64_t)v;
    }
    case 4: {
        uint32_t v;
        memcpy(&v, p, 4);
        return sign ? (int64_t)(int32_t)v : (int64_t)v;
    }
    default: {
        int64_t v;
        memcpy(&v, p, 8);
        return v;
    }
    }
}

void setInt(Staged &s, const Field &f, int chan, int64_t v)
{
    uint8_t *p = at(s, f, chan);
    switch (f.size) {
    case 1:
        *p = (uint8_t)v;
        break;
    case 2: {
        uint16_t x = (uint16_t)v;
        memcpy(p, &x, 2);
        break;
    }
    case 4: {
        uint32_t x = (uint32_t)v;
        memcpy(p, &x, 4);
        break;
    }
    default:
        memcpy(p, &v, 8);
    }
}

void markHas(Staged &s, const Field &f, int chan)
{
    if (f.has != 0xFFFF)
        *((uint8_t *)&s + f.has + shift(f, chan)) = 1;
}

// Whether both hold the same value for a field (its own bit only; text up to its end)
bool sameValue(const Staged &a, const Staged &b, const Field &f, int chan)
{
    if (f.kind == FK::Bit)
        return ((getInt(a, f, chan) ^ getInt(b, f, chan)) & f.hi) == 0;
    if (f.kind == FK::Text)
        return strncmp((const char *)at(a, f, chan), (const char *)at(b, f, chan), f.size) == 0;
    return memcmp(at(a, f, chan), at(b, f, chan), f.size) == 0;
}

float getFloat(const Staged &s, const Field &f, int chan)
{
    float v;
    memcpy(&v, at(s, f, chan), sizeof(v));
    return v;
}

bool isEditable(FK k)
{
    return k != FK::Info && k != FK::Action && k != FK::Link && k != FK::ChannelLink;
}

const char *choiceLabel(const Field &f, int64_t v)
{
    for (int i = 0; i < f.nChoices; i++)
        if (f.choices[i].value == v)
            return f.choices[i].label;
    return nullptr;
}

void describePsk(const meshtastic_ChannelSettings_psk_t &psk, int chan, char *buf, size_t n)
{
    if (psk.size == 0)
        snprintf(buf, n, chan > 0 ? "same as primary" : "none");
    else if (psk.size == 1 && psk.bytes[0] == 0)
        snprintf(buf, n, "none");
    else if (psk.size == 1 && psk.bytes[0] == 1)
        snprintf(buf, n, "default (public)");
    else if (psk.size == 1)
        snprintf(buf, n, "simple %d (public)", psk.bytes[0] - 1);
    else
        snprintf(buf, n, "AES-%d private", psk.size * 8);
}

bool parseIp(const char *s, uint32_t &out)
{
    unsigned a, b, c, d;
    char tail;
    if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
        return false;
    out = a | (b << 8) | (c << 16) | (d << 24);
    return true;
}

} // namespace

bool Settings::checkTables(char *err, size_t n)
{
    for (int p = 0; p < P_COUNT; p++) {
        const Page &pg = PAGES[p];
        for (int i = 0; i < pg.count; i++) {
            const Field &f = pg.fields[i];
            const char *name = f.label ? f.label : "channel";
            const size_t reach = f.off + f.size + (f.perChannel ? (CHANNELS - 1) * sizeof(meshtastic_Channel) : 0);
            const char *bad = nullptr;
            if (isEditable(f.kind) && (f.size == 0 || reach > sizeof(Staged)))
                bad = "outside the staged settings";
            else if ((f.kind == FK::Bool || f.kind == FK::NotBool) && f.size != 1)
                bad = "not a bool";
            else if ((f.kind == FK::Float || f.kind == FK::Deg || f.kind == FK::Ip) && f.size != 4)
                bad = "wrong size";
            else if ((f.kind == FK::Enum || f.kind == FK::Int || f.kind == FK::Bit) && f.size != 1 && f.size != 2 && f.size != 4)
                bad = "wrong size";
            else if (f.kind == FK::Enum && (!f.choices || !f.nChoices))
                bad = "no choices";
            else if (f.kind == FK::Text && f.hi >= f.size)
                bad = "limit leaves no room for the terminator";
            else if (f.kind == FK::Psk && f.size != sizeof(meshtastic_ChannelSettings_psk_t))
                bad = "not a key";
            else if (f.kind == FK::Link && (f.hi <= 0 || f.hi >= P_COUNT))
                bad = "links nowhere";
            else if (f.kind == FK::ChannelLink && (f.hi < 0 || f.hi >= CHANNELS))
                bad = "no such channel";
            else if (f.has != 0xFFFF &&
                     f.has + (f.perChannel ? (CHANNELS - 1) * sizeof(meshtastic_Channel) : 0) >= sizeof(Staged))
                bad = "flag outside the staged settings";
            else if (f.kind == FK::Int && f.lo > f.hi)
                bad = "limits reversed";
            if (bad) {
                snprintf(err, n, "%s / %s: %s", PAGES[p].title, name, bad);
                return false;
            }
        }
    }
    return true;
}

Settings::Settings(SettingsBackend &backend) : _backend(backend), _live(&_copies[0]), _staged(&_copies[1])
{
    memset(_live, 0, sizeof(Staged));
    memset(_staged, 0, sizeof(Staged));
    _stack[0] = {P_ROOT, 0, 0, 0};
}

Settings::~Settings() = default;

void Settings::open()
{
    // Keep edits made before leaving; otherwise start from what the device has now
    if (changes() == 0 && !_restarting) {
        _backend.load(*_live);
        memcpy(_staged, _live, sizeof(Staged));
    }
    _depth = 0;
    _stack[0] = {P_ROOT, 0, 0, 0};
    _mode = Mode::Browse;
    rebuild();
}

void Settings::refreshIfClean()
{
    if (changes() || _restarting || _mode != Mode::Browse)
        return;
    _backend.load(*_live);
    memcpy(_staged, _live, sizeof(Staged));
    rebuild();
}

bool Settings::rowVisible(const Field &f, int chan) const
{
    if (f.kind == FK::Action && f.hi == ACT_SAVE)
        return changes() > 0;
    return !f.visible || f.visible(*_staged, chan);
}

void Settings::rebuild()
{
    _changes = -1; // every edit ends in a rebuild
    Level &lv = _stack[_depth];
    const Page &p = PAGES[lv.page];
    _rowCount = 0;
    for (int i = 0; i < p.count && _rowCount < (int)(sizeof(_rows) / sizeof(_rows[0])); i++)
        if (rowVisible(p.fields[i], lv.chan))
            _rows[_rowCount++] = (int16_t)i;
    if (lv.index >= _rowCount)
        lv.index = _rowCount ? _rowCount - 1 : 0;
    if (lv.index < 0)
        lv.index = 0;
    keepVisible(lv.top, lv.index, rows(), _rowCount);
}

const Field &Settings::field(int row) const
{
    return PAGES[_stack[_depth].page].fields[_rows[row]];
}

bool Settings::changed(const Field &f, int chan) const
{
    if (!isEditable(f.kind))
        return false;
    return memcmp(at(*_staged, f, chan), at(*_live, f, chan), f.size) != 0;
}

int Settings::changes() const
{
    if (_changes >= 0)
        return _changes;
    int n = 0;
    for (int p = 0; p < P_COUNT; p++) {
        const Page &pg = PAGES[p];
        const int chans = p == P_CHANNEL ? CHANNELS : 1;
        for (int c = 0; c < chans; c++)
            for (int i = 0; i < pg.count; i++)
                if (changed(pg.fields[i], c))
                    n++;
    }
    return _changes = n;
}

void Settings::value(const Field &f, int chan, char *buf, size_t n) const
{
    buf[0] = 0;
    switch (f.kind) {
    case FK::Bool:
    case FK::NotBool:
    case FK::Bit: {
        const int64_t v = getInt(*_staged, f, chan);
        snprintf(buf, n, "%s", (f.kind == FK::Bit ? (v & f.hi) != 0 : (v != 0) != (f.kind == FK::NotBool)) ? "on" : "off");
        break;
    }
    case FK::Int:
        snprintf(buf, n, "%lld", (long long)getInt(*_staged, f, chan));
        break;
    case FK::Enum: {
        const int64_t v = getInt(*_staged, f, chan);
        const char *l = choiceLabel(f, v);
        if (l)
            snprintf(buf, n, "%s", l);
        else
            snprintf(buf, n, "%lld", (long long)v);
        break;
    }
    case FK::Float:
        snprintf(buf, n, "%g", (double)getFloat(*_staged, f, chan));
        break;
    case FK::Deg:
        snprintf(buf, n, "%.5f", getInt(*_staged, f, chan) / 1e7);
        break;
    case FK::Text: {
        const char *s = (const char *)at(*_staged, f, chan);
        if (!s[0])
            snprintf(buf, n, "(empty)");
        else if (f.hint == SECRET)
            snprintf(buf, n, "********");
        else
            snprintf(buf, n, "%.*s", (int)f.size, s);
        break;
    }
    case FK::Ip: {
        const uint32_t v = (uint32_t)getInt(*_staged, f, chan);
        snprintf(buf, n, "%u.%u.%u.%u", (unsigned)(v & 0xFF), (unsigned)((v >> 8) & 0xFF), (unsigned)((v >> 16) & 0xFF),
                 (unsigned)(v >> 24));
        break;
    }
    case FK::Psk:
        describePsk(*(const meshtastic_ChannelSettings_psk_t *)at(*_staged, f, chan), chan, buf, n);
        break;
    case FK::Info:
        _backend.info((int)f.hi, buf, n);
        break;
    case FK::Link:
        snprintf(buf, n, ">");
        break;
    case FK::ChannelLink: {
        const meshtastic_Channel &c = _staged->channel[f.hi];
        if (f.hi > 0 && c.role == meshtastic_Channel_Role_DISABLED)
            snprintf(buf, n, "off  >");
        else
            snprintf(buf, n, "%s  >", c.role == meshtastic_Channel_Role_PRIMARY ? "primary" : "secondary");
        break;
    }
    case FK::Action:
        break;
    }
}

void Settings::push(int page, int chan)
{
    if (_depth + 1 >= (int)(sizeof(_stack) / sizeof(_stack[0])))
        return;
    _stack[++_depth] = {(uint8_t)page, (int8_t)chan, 0, 0};
    rebuild();
}

void Settings::startEdit(const Field &f)
{
    const int chan = _stack[_depth].chan;
    _editField = &f;
    _edit[0] = 0;
    switch (f.kind) {
    case FK::Text:
        snprintf(_edit, sizeof(_edit), "%.*s", (int)f.size, (const char *)at(*_staged, f, chan));
        break;
    case FK::Int:
    case FK::Float:
    case FK::Deg:
    case FK::Ip:
        value(f, chan, _edit, sizeof(_edit));
        break;
    default:
        break;
    }
    _mode = Mode::Edit;
}

void Settings::commitEdit(uint32_t now)
{
    const Field &f = *_editField;
    const int chan = _stack[_depth].chan;
    char err[64] = "";
    char *end = nullptr;
    if (f.kind == FK::Deg || f.kind == FK::Float) { // shown rounded: entered as it was, it stays exactly what it was
        char was[24];
        value(f, chan, was, sizeof(was));
        if (strcmp(_edit, was) == 0) {
            _mode = Mode::Browse;
            return;
        }
    }
    switch (f.kind) {
    case FK::Text: {
        if (strlen(_edit) > (size_t)f.hi) {
            snprintf(err, sizeof(err), "too long: %d bytes at most", (int)f.hi);
            break;
        }
        if (f.lo > 0 && strspn(_edit, " ") == strlen(_edit)) {
            snprintf(err, sizeof(err), "cannot be blank");
            break;
        }
        char *dst = (char *)at(*_staged, f, chan);
        memset(dst, 0, f.size);
        memcpy(dst, _edit, strlen(_edit));
        break;
    }
    case FK::Int: {
        const long long v = strtoll(_edit, &end, 10);
        if (end == _edit || *end)
            snprintf(err, sizeof(err), "enter a whole number");
        else if ((v < f.lo || v > f.hi) && !(v == 0 && f.zeroOk))
            snprintf(err, sizeof(err), "allowed: %lld to %lld%s", (long long)f.lo, (long long)f.hi, f.zeroOk ? ", or 0" : "");
        else
            setInt(*_staged, f, chan, v);
        break;
    }
    case FK::Float: {
        const float v = strtof(_edit, &end);
        if (end == _edit || *end || isnan(v))
            snprintf(err, sizeof(err), "enter a number");
        else if ((v < f.lo || v > f.hi) && !(v == 0 && f.zeroOk))
            snprintf(err, sizeof(err), "allowed: %lld to %lld%s", (long long)f.lo, (long long)f.hi, f.zeroOk ? ", or 0" : "");
        else
            memcpy(at(*_staged, f, chan), &v, sizeof(v));
        break;
    }
    case FK::Deg: {
        const double v = strtod(_edit, &end);
        if (end == _edit || *end || isnan(v) || v < f.lo || v > f.hi)
            snprintf(err, sizeof(err), "allowed: %lld to %lld degrees", (long long)f.lo, (long long)f.hi);
        else
            setInt(*_staged, f, chan, (int64_t)llround(v * 1e7));
        break;
    }
    case FK::Ip: {
        uint32_t ip;
        if (!parseIp(_edit, ip))
            snprintf(err, sizeof(err), "enter an address like 192.168.1.20");
        else
            setInt(*_staged, f, chan, ip);
        break;
    }
    default:
        break;
    }
    if (err[0]) {
        _notice.say(err, now);
        return; // stay in the editor so the entry can be fixed
    }
    markHas(*_staged, f, chan);
    _mode = Mode::Browse;
    rebuild();
}

void Settings::pickChoice(uint32_t now)
{
    const int choice = _pick[_pickIndex].value;
    _mode = Mode::Browse;
    if (_pickFor == PickFor::Exit) { // "Save and apply" is handled in input(), before this
        if (choice == 1) {
            memcpy(_staged, _live, sizeof(Staged));
            _restarting = false;
            _notice.say("changes discarded", now);
            rebuild();
        }
        return;
    }
    const Field &f = *_editField;
    const int chan = _stack[_depth].chan;
    if (f.kind == FK::Psk) {
        if (choice == PSK_KEEP) {
            rebuild();
            return;
        }
        auto &psk = *(meshtastic_ChannelSettings_psk_t *)at(*_staged, f, chan);
        memset(&psk, 0, sizeof(psk));
        if (choice == PSK_NEW_128 || choice == PSK_NEW_256) {
            psk.size = choice == PSK_NEW_128 ? 16 : 32;
            _backend.randomBytes(psk.bytes, psk.size);
        } else {
            psk.size = 1;
            psk.bytes[0] = (uint8_t)choice; // 0 = no encryption, 1 = default key
        }
    } else {
        setInt(*_staged, f, chan, choice);
        // A channel being switched on needs settings and a key of its own
        meshtastic_Channel &c = _staged->channel[chan];
        if (f.perChannel && f.kind == FK::Enum && f.choices == C_SECONDARY_ROLE) {
            c.index = (int8_t)chan;
            if (choice == meshtastic_Channel_Role_DISABLED && _live->channel[chan].role == meshtastic_Channel_Role_DISABLED) {
                c = _live->channel[chan]; // switched on and off again: nothing to save
            } else if (choice != meshtastic_Channel_Role_DISABLED) {
                c.has_settings = true;
                if (c.settings.psk.size == 0) {
                    c.settings.psk.size = 32;
                    _backend.randomBytes(c.settings.psk.bytes, 32);
                }
            }
        }
    }
    markHas(*_staged, f, chan);
    rebuild();
}

bool Settings::offered(const Field &f, int32_t v) const
{
    // Choices that would leave the pager unable to reach the mesh or the phone
    if (f.choices == C_REGION)
        return v != meshtastic_Config_LoRaConfig_RegionCode_UNSET && v != meshtastic_Config_LoRaConfig_RegionCode_LORA_24;
    if (f.choices == C_DISPLAY_MODE)
        return v != meshtastic_Config_DisplayConfig_DisplayMode_COLOR; // turns Bluetooth off
    if (f.choices == C_THEME)
        return v != THEME_WUBB || themeId() == THEME_WUBB; // the Easter egg stays hidden until found
    return true;
}

// Says which edited setting the firmware refused or corrected, and what it has instead
void Settings::sayRefused(const Field *first, int chan, int count, uint32_t now)
{
    char msg[sizeof(_notice.text)], more[16] = "", is[16];
    if (count > 1)
        snprintf(more, sizeof(more), " (+%d more)", count - 1);
    if (_restarting) {
        snprintf(msg, sizeof(msg), "not accepted: %.24s%s - restarting...", first->label, more);
    } else {
        value(*first, chan, is, sizeof(is)); // _staged is what the device has by now
        snprintf(msg, sizeof(msg), "not accepted: %.24s is %s%s", first->label, is, more);
    }
    _notice.say(msg, now);
}

bool Settings::save(uint32_t now)
{
    _refused = false;
    if (!changes()) {
        _notice.say("nothing to save", now);
        return false;
    }
    if (_live->config.security.is_managed) {
        _notice.say("managed by an admin: change it from their node", now);
        return false;
    }
    // Start from what the device has now and change only the fields edited here, so changes made
    // meanwhile by the phone or the firmware (new keys, for one) are not overwritten.
    Staged *fresh = &_copies[2], *out = &_copies[3];
    _backend.load(*fresh);
    memcpy(out, fresh, sizeof(Staged));
    for (int p = 0; p < P_COUNT; p++) {
        const Page &pg = PAGES[p];
        const int chans = p == P_CHANNEL ? CHANNELS : 1;
        for (int c = 0; c < chans; c++)
            for (int i = 0; i < pg.count; i++) {
                const Field &f = pg.fields[i];
                if (!changed(f, c))
                    continue;
                memcpy(at(*out, f, c), at(*_staged, f, c), f.size);
                markHas(*out, f, c);
            }
    }
    for (int c = 1; c < CHANNELS; c++)
        if (memcmp(&_staged->channel[c], &_live->channel[c], sizeof(meshtastic_Channel)) != 0) {
            out->channel[c].index = (int8_t)c;
            out->channel[c].has_settings = _staged->channel[c].has_settings;
        }

    char msg[64] = "";
    if (out->config.position.fixed_position && !fresh->config.position.fixed_position && !out->fixed.latitude_i &&
        !out->fixed.longitude_i)
        snprintf(msg, sizeof(msg), "enter latitude and longitude first");
    const bool restarting = msg[0] ? false : _backend.apply(*fresh, *out, msg, sizeof(msg));
    if (msg[0]) {
        _notice.say(msg, now);
        rebuild();
        return false;
    }
    // The firmware refuses or corrects some values without a word (a region, radio settings, MQTT), so
    // compare what it holds now with what was edited
    Staged *device = fresh;
    _backend.load(*device);
    const Field *first = nullptr;
    int firstChan = 0, count = 0;
    for (int p = 0; p < P_COUNT; p++) {
        const int chans = p == P_CHANNEL ? CHANNELS : 1;
        for (int c = 0; c < chans; c++)
            for (int i = 0; i < PAGES[p].count; i++) {
                const Field &f = PAGES[p].fields[i];
                if (!changed(f, c) || !rowVisible(f, c) || sameValue(*_staged, *_live, f, c) ||
                    sameValue(*_staged, *device, f, c))
                    continue;
                if (!count++)
                    first = &f, firstChan = c;
            }
    }
    _refused = count > 0;
    _restarting = _restarting || restarting;
    if (!restarting) {
        memcpy(_live, device, sizeof(Staged));
        memcpy(_staged, _live, sizeof(Staged));
    }
    if (_refused)
        sayRefused(first, firstChan, count, now);
    else
        _notice.say(restarting ? "saved - MeshDog is restarting..." : "saved", now);
    rebuild();
    return true;
}

void Settings::activate(uint32_t now)
{
    if (!_rowCount)
        return;
    const Field &f = field(_stack[_depth].index);
    const int chan = _stack[_depth].chan;
    switch (f.kind) {
    case FK::Bool:
    case FK::NotBool:
    case FK::Bit:
        setInt(*_staged, f, chan, f.kind == FK::Bit ? getInt(*_staged, f, chan) ^ f.hi : !getInt(*_staged, f, chan));
        markHas(*_staged, f, chan);
        rebuild();
        break;
    case FK::Enum:
    case FK::Psk: {
        _editField = &f;
        _pickFor = PickFor::Field;
        const Choice *all = f.kind == FK::Psk ? C_PSK_CHOICES : f.choices;
        const int n = f.kind == FK::Psk ? count(C_PSK_CHOICES) : f.nChoices;
        _pickCount = 0;
        for (int i = 0; i < n && _pickCount < (int)(sizeof(_pickBuf) / sizeof(_pickBuf[0])); i++)
            if (f.kind == FK::Psk || offered(f, all[i].value))
                _pickBuf[_pickCount++] = all[i];
        _pick = _pickBuf;
        _pickIndex = 0;
        const int64_t cur = f.kind == FK::Psk ? -1 : getInt(*_staged, f, chan);
        for (int i = 0; i < _pickCount; i++)
            if (_pick[i].value == cur)
                _pickIndex = i;
        _pickTop = _pickIndex > 3 ? _pickIndex - 3 : 0;
        _mode = Mode::Pick;
        break;
    }
    case FK::Int:
    case FK::Float:
    case FK::Deg:
    case FK::Text:
    case FK::Ip:
        startEdit(f);
        break;
    case FK::Link:
        push((int)f.hi, 0);
        break;
    case FK::ChannelLink:
        push(P_CHANNEL, (int)f.hi);
        break;
    case FK::Action:
        if (f.hi == ACT_SAVE) {
            save(now);
        } else if (f.confirm) {
            _confirmField = &f;
            _mode = Mode::Confirm;
        } else {
            _backend.action((int)f.hi);
            if (const char *note = _backend.actionNote())
                _notice.say(note, now);
        }
        break;
    case FK::Info: { // the whole value, for one too long for its row
        char buf[80];
        _backend.info((int)f.hi, buf, sizeof(buf));
        if (buf[0])
            _notice.say(buf, now);
        break;
    }
    }
}

void Settings::back()
{
    if (_depth > 0) {
        _depth--;
        rebuild();
        return;
    }
    if (changes()) {
        _pickFor = PickFor::Exit;
        _pick = C_EXIT_CHOICES;
        _pickCount = count(C_EXIT_CHOICES);
        _pickIndex = 0;
        _pickTop = 0;
        _mode = Mode::Pick;
    }
}

bool Settings::input(Key k, char c, uint32_t now)
{
    if (_mode == Mode::Edit) {
        const Field &f = *_editField;
        if (k == Key::Press) {
            commitEdit(now);
        } else if (k == Key::Cancel || (k == Key::Back && !_edit[0])) {
            _mode = Mode::Browse;
        } else if (k == Key::Back) {
            dropChar(_edit);
        } else if (k == Key::DeleteWord) {
            deleteWord(_edit);
        } else if (k == Key::Char) {
            const size_t len = strlen(_edit);
            const size_t max = f.kind == FK::Text ? (size_t)f.hi : 20;
            if (len < max && len + 1 < sizeof(_edit)) {
                _edit[len] = c;
                _edit[len + 1] = 0;
            }
        } else if ((k == Key::Next || k == Key::Prev) && f.kind == FK::Int) {
            // The wheel nudges numbers, which beats typing digits with Alt on this keyboard
            long long v = strtoll(_edit, nullptr, 10); // at most LLONG_MAX, however much was typed
            if (v <= f.hi)
                v += k == Key::Next ? 1 : -1;
            if (v > f.hi)
                v = f.hi;
            if (v < f.lo && !(f.zeroOk && v == 0))
                v = f.zeroOk && k == Key::Prev ? 0 : f.lo;
            snprintf(_edit, sizeof(_edit), "%lld", v);
        }
        return true;
    }
    if (_mode == Mode::Pick) {
        if (k == Key::Next && _pickIndex + 1 < _pickCount)
            _pickIndex++;
        else if (k == Key::Prev && _pickIndex > 0)
            _pickIndex--;
        else if (k == Key::Press) {
            const int choice = _pick[_pickIndex].value;
            if (_pickFor == PickFor::Exit && choice == 0) {
                _mode = Mode::Browse;
                if (save(now) && !_restarting && !_refused)
                    return false; // saved without a restart: leave; anything refused stays to show why
            } else {
                const bool leaving = _pickFor == PickFor::Exit && choice == 1;
                pickChoice(now);
                if (leaving)
                    return false;
            }
        } else if (k == Key::Back || k == Key::Cancel)
            _mode = Mode::Browse;
        keepVisible(_pickTop, _pickIndex, pickRows());
        return true;
    }
    if (_mode == Mode::Confirm) {
        if (k == Key::Press) {
            _mode = Mode::Browse;
            _backend.action((int)_confirmField->hi);
            const char *note = _backend.actionNote();
            _notice.say(note ? note : "sent", now);
        } else if (k == Key::Back || k == Key::Cancel) {
            _mode = Mode::Browse;
        }
        return true;
    }

    Level &lv = _stack[_depth];
    if (k == Key::Next && lv.index + 1 < _rowCount) {
        lv.index++;
    } else if (k == Key::Prev && lv.index > 0) {
        lv.index--;
    } else if (k == Key::Press) {
        activate(now);
    } else if (k == Key::Back || k == Key::Cancel) {
        if (_depth == 0 && !changes())
            return false;
        back();
    }
    rebuild();
    return true;
}

void Settings::draw(lgfx::LGFXBase &g, uint32_t now)
{
    const Level &lv = _stack[_depth];
    char title[48];
    if (lv.page == P_CHANNEL)
        snprintf(title, sizeof(title), "CHANNEL %d", lv.chan + 1);
    else
        snprintf(title, sizeof(title), "%s", PAGES[lv.page].title);
    text(g, title, 8, 22, ACCENT);
    const int n = changes();
    if (n) {
        char b[24];
        snprintf(b, sizeof(b), "%d unsaved", n);
        text(g, b, WIDTH - 8, 22, AMBER, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));

    for (int r = 0; r < rows() && lv.top + r < _rowCount; r++) {
        const int row = lv.top + r;
        const Field &f = field(row);
        const int y = LIST_Y + r * rowH();
        const bool sel = row == lv.index;
        if (sel)
            rowHighlight(g, y, rowH());
        char label[48];
        if (f.kind == FK::ChannelLink) {
            const meshtastic_Channel &c = _staged->channel[f.hi];
            snprintf(label, sizeof(label), "%d  %s", (int)f.hi + 1,
                     c.settings.name[0] ? c.settings.name : (f.hi == 0 ? "(preset name)" : "-"));
        } else {
            snprintf(label, sizeof(label), "%s", f.label);
        }
        const bool isAction = f.kind == FK::Action;
        const bool danger = isAction && (f.hi == ACT_FACTORY_DEVICE || f.hi == ACT_FACTORY_CONFIG || f.hi == ACT_NODEDB_RESET);
        // A menu of actions (Update over WiFi) reads as one: the same colour as the actions beside it
        bool actionMenu = f.kind == FK::Link;
        for (int i = 0; actionMenu && i < PAGES[f.hi].count; i++)
            actionMenu = PAGES[f.hi].fields[i].kind == FK::Action;
        const uint32_t labelColor = isAction || actionMenu ? (f.hi == ACT_SAVE && isAction ? AMBER
                                                              : danger                     ? RED
                                                                                           : ACCENT)
                                                           : (sel ? TEXT : DIM);
        text(g, label, 10, y + 1, labelColor, body());
        g.setFont(body());
        const int labelW = g.textWidth(label);
        char v[96];
        value(f, lv.chan, v, sizeof(v));
        char clean[96];
        ascii(v, clean, sizeof(clean));
        fit(g, clean, WIDTH - 30 - labelW - 16, body());
        const bool ch = changed(f, lv.chan);
        uint32_t color = ch ? AMBER : TEXT;
        if (!ch && (f.kind == FK::Bool || f.kind == FK::NotBool || f.kind == FK::Bit))
            color = strcmp(v, "on") == 0 ? ACCENT : DIM;
        if (f.kind == FK::Link || f.kind == FK::ChannelLink || f.kind == FK::Info)
            color = DIM;
        text(g, clean, WIDTH - 12, y + 1, color, body(), lgfx::textdatum_t::top_right);
    }
    scrollBar(g, LIST_Y, rowH(), rows(), _rowCount, lv.top);

    // Footer: what the selected setting means, or how to get around
    const char *foot = "wheel: move   press: change   backspace: back";
    if (_rowCount && field(lv.index).hint && field(lv.index).hint != SECRET)
        foot = field(lv.index).hint;
    text(g, foot, WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2, lgfx::textdatum_t::top_center);

    if (_mode == Mode::Pick) {
        const int x = 110, w = 260, y = 30, h = 166;
        g.fillRoundRect(x, y, w, h, 6, rgb(g, PANEL));
        g.drawRoundRect(x, y, w, h, 6, rgb(g, ACCENT));
        text(g, _pickFor == PickFor::Exit ? "Unsaved changes" : _editField->label, x + 10, y + 6, ACCENT);
        int64_t cur = -1;
        if (_pickFor == PickFor::Field && _editField->kind == FK::Enum)
            cur = getInt(*_staged, *_editField, lv.chan);
        const int ph = largeText ? 26 : 19;
        for (int r = 0; r < pickRows() && _pickTop + r < _pickCount; r++) {
            const int i = _pickTop + r;
            const int ry = y + 28 + r * ph;
            if (i == _pickIndex)
                g.fillRect(x + 4, ry - 1, w - 8, ph, rgb(g, LINE));
            char b[48];
            snprintf(b, sizeof(b), "%s%s", _pick[i].value == cur ? "* " : "  ", _pick[i].label);
            text(g, b, x + 10, ry, i == _pickIndex ? ACCENT : TEXT, body());
        }
    } else if (_mode == Mode::Edit) {
        const Field &f = *_editField;
        const int x = 30, w = 420, y = 64, h = 96;
        g.fillRoundRect(x, y, w, h, 6, rgb(g, PANEL));
        g.drawRoundRect(x, y, w, h, 6, rgb(g, ACCENT));
        text(g, f.label, x + 10, y + 8, ACCENT);
        if (f.hint && f.hint != SECRET)
            text(g, f.hint, x + w - 10, y + 8, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
        g.drawRect(x + 10, y + 32, w - 20, 24, rgb(g, ACCENT_DIM));
        char shown[240];
        ascii(_edit, shown, sizeof(shown));
        if (f.hint == SECRET) // show only the last character typed
            for (char *q = shown; *q && q[1]; q++)
                *q = '*';
        // Keep the end of long entries in view
        g.setFont(body());
        const char *tail = shown;
        while (*tail && g.textWidth(tail) > w - 40)
            tail++;
        const int ty = largeText ? y + 33 : y + 36;
        text(g, tail, x + 16, ty, TEXT, body());
        g.setFont(body());
        if ((now / 500) & 1)
            g.fillRect(x + 17 + g.textWidth(tail), ty, 7, largeText ? 20 : 15, rgb(g, ACCENT));
        const char *how = f.kind == FK::Int ? "enter: done   wheel: -/+   alt+key: digits   alt+del: cancel"
                                            : "enter: done   del: erase   alt+del: cancel";
        text(g, how, x + w / 2, y + 68, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    } else if (_mode == Mode::Confirm) {
        const int x = 70, w = 340, y = 70, h = 84;
        g.fillRoundRect(x, y, w, h, 6, rgb(g, PANEL));
        g.drawRoundRect(x, y, w, h, 6, rgb(g, AMBER));
        char q[64];
        snprintf(q, sizeof(q), "%s?", _confirmField->label);
        text(g, q, x + w / 2, y + 12, AMBER, &fonts::Font2, lgfx::textdatum_t::top_center);
        if (_confirmField->hint)
            text(g, _confirmField->hint, x + w / 2, y + 34, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);
        text(g, "press: yes   backspace: no", x + w / 2, y + 58, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    }

    _notice.draw(g, now, 168, _restarting); // the restart notice stays until the device restarts
}

} // namespace pagerui
#endif
