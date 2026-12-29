#!/usr/bin/env python3
# Regenerates src/graphics/pagerui/PagerSettingsChoices.h (MeshDog's option lists) from the protobuf headers.
# Usage: bin/meshdog_gen_choices.py
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = os.path.join(ROOT, "src/mesh/generated/meshtastic/")
src = "".join(
    open(G + f).read()
    for f in [
        "config.pb.h",
        "module_config.pb.h",
        "channel.pb.h",
        "atak.pb.h",
        "mesh.pb.h",
    ]
)


def enum(name):
    m = re.search(r"typedef enum _%s \{(.*?)\} %s;" % (name, name), src, re.S)
    assert m, name
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    return [
        (v, int(n, 0)) for v, n in re.findall(r"%s_(\w+)\s*=\s*(-?\w+)" % name, body)
    ]


STRIP = {
    "OLED": "OLED_",
    "SERIAL_BAUD": "BAUD_",
    "AUDIO_BAUD": "CODEC2_",
    "SIGNATURE": "PACKET_SIGNATURE_POLICY_",
}


def pretty(s, kind):
    if kind == "keep":
        return s
    w = s.replace("_", " ").lower()
    for a in [
        "tak",
        "gps",
        "mqtt",
        "dop",
        "hvdop",
        "msl",
        "ble",
        "nmea",
        "oled",
        "sx126x",
        "udp",
        "ip",
        "tlora",
        "lora",
        "pir",
        "i2s",
    ]:
        w = re.sub(r"\b%s\b" % a, a.upper(), w)
    w = (
        w.replace("ssd", "SSD")
        .replace("sh11", "SH11")
        .replace(" ve ", " VE ")
        .replace("ws85", "WS85")
        .replace("caltopo", "CalTopo")
        .replace("rto", "RTO")
        .replace("textmsg", "text msg")
        .replace("logtext", "log text")
    )
    return w[0].upper() + w[1:]


tables = [
    ("ROLE", "meshtastic_Config_DeviceConfig_Role", ""),
    ("REBROADCAST", "meshtastic_Config_DeviceConfig_RebroadcastMode", ""),
    ("BUZZER", "meshtastic_Config_DeviceConfig_BuzzerMode", ""),
    ("GPS_MODE", "meshtastic_Config_PositionConfig_GpsMode", ""),
    ("ADDRESS_MODE", "meshtastic_Config_NetworkConfig_AddressMode", "keep"),
    ("UNITS", "meshtastic_Config_DisplayConfig_DisplayUnits", ""),
    ("OLED", "meshtastic_Config_DisplayConfig_OledType", "keep"),
    ("DISPLAY_MODE", "meshtastic_Config_DisplayConfig_DisplayMode", ""),
    ("COMPASS", "meshtastic_Config_DisplayConfig_CompassOrientation", ""),
    ("REGION", "meshtastic_Config_LoRaConfig_RegionCode", "keep"),
    ("PRESET", "meshtastic_Config_LoRaConfig_ModemPreset", ""),
    ("PAIRING", "meshtastic_Config_BluetoothConfig_PairingMode", ""),
    ("SIGNATURE", "meshtastic_Config_SecurityConfig_PacketSignaturePolicy", ""),
    ("SERIAL_BAUD", "meshtastic_ModuleConfig_SerialConfig_Serial_Baud", "keep"),
    ("SERIAL_MODE", "meshtastic_ModuleConfig_SerialConfig_Serial_Mode", ""),
    ("AUDIO_BAUD", "meshtastic_ModuleConfig_AudioConfig_Audio_Baud", "keep"),
    ("TRIGGER", "meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType", ""),
    ("TEAM", "meshtastic_Team", ""),
    ("TAK_ROLE", "meshtastic_MemberRole", ""),
    ("HARDWARE", "meshtastic_HardwareModel", "keep"),
    ("ROUTING_ERROR", "meshtastic_Routing_Error", ""),
]
out = [
    "// Generated from the firmware protobuf headers by bin/meshdog_gen_choices.py. Option lists for the settings screens.",
    "#pragma once",
    '#include "PagerSettings.h"',
    "",
    "namespace pagerui",
    "{",
    "",
]
for t, e, k in tables:
    vals = [
        (v[len(STRIP.get(t, "")) :] if v.startswith(STRIP.get(t, "")) else v, n)
        for v, n in enum(e)
    ]
    if t in STRIP:
        k = ""
    out.append(
        "constexpr Choice C_%s[] = {%s};"
        % (t, ", ".join('{%d, "%s"}' % (n, pretty(v, k)) for v, n in vals))
    )
out += ["", "} // namespace pagerui", ""]
open(
    (
        sys.argv[1]
        if len(sys.argv) > 1
        else os.path.join(ROOT, "src/graphics/pagerui/PagerSettingsChoices.h")
    ),
    "w",
).write("\n".join(out))
