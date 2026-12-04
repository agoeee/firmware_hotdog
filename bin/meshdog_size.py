#!/usr/bin/env python3
# What fills the flash and RAM of a firmware ELF, grouped by library or part, from its symbol table
# (still named after link-time optimisation, unlike the map's object files).
# Usage: bin/meshdog_size.py <firmware.elf> <path to nm> [top]
import collections, re, subprocess, sys

elf, nm = sys.argv[1], sys.argv[2]
top = int(sys.argv[3]) if len(sys.argv) > 3 else 40
out = subprocess.run([nm, "-S", "--size-sort", "-C", elf], capture_output=True, text=True, check=True).stdout

GROUPS = [  # first match wins
    ("MeshDog UI", r"pagerui::|Pager[A-Z]\w*|FirmwareSettings|FirmwareNodes|FirmwareChats|MeshDogModule|drawHotdog|drawMamba|pagerChat|pagerSignal|pagerTrace|pagerSend|pagerLoadTheme|pagerStoreTheme|pagerReadTile"),
    ("LovyanGFX", r"lgfx::|lgfx_|fonts::"),
    ("Audio (ESP8266Audio, SAM, codecs)", r"Audio|ESP8266SAM|SAM|libmad|mp3|aac|opus|codec2|audio_driver"),
    ("Standard screen leftovers", r"OLEDDisplay|graphics::|Screen::|UIRenderer|NodeListRenderer|MessageRenderer|CompassRenderer|SharedUIDisplay"),
    ("Bluetooth (NimBLE)", r"ble_|nimble|NimBLE|npl_|BLE"),
    ("Crypto (mbedTLS etc.)", r"mbedtls|psa_|Crypto|AES|SHA|Curve25519|ed25519|x25519|chacha|poly1305"),
    ("Wi-Fi and networking", r"wifi|WiFi|esp_netif|lwip|tcp_|udp_|ip4|ip6|dhcp|dns|mqtt|MQTT|PubSub|http|esp_http|WebServer"),
    ("Protobuf (nanopb and tables)", r"pb_|meshtastic_\w+_(msg|fields)"),
    ("Radio (RadioLib)", r"RadioLib|SX12|LR11|SX127|RF95|PhysicalLayer|Module::"),
    ("Sensors and telemetry", r"Sensor|Telemetry|Adafruit|BME|BMP|SHT|INA|MPU|LIS|BMI|ICM|QMC|MLX|Sensirion|SCD|PMS|OPT3001|DFRobot"),
    ("Meshtastic modules", r"Module\b|Module::|\w+Module\w*"),
    ("Meshtastic core", r"NodeDB|Router|MeshService|Channels|PhoneAPI|PowerFSM|Power::|GPS|RadioInterface|Mesh\w+|AdminKeys|Throttle|OSThread|concurrency::"),
    ("File system", r"littlefs|lfs_|LittleFS|vfs|SafeFile|fs::|FSCom|SD\b|sdmmc|ff_|f_"),
    ("ESP-IDF and Arduino core", r"esp_|rtc_|spi_|i2c_|uart_|gpio_|xQueue|xTask|vTask|prvXxx|heap_|multi_heap|nvs_|Arduino|HardwareSerial|String::|Print::|Wire|TwoWire|SPIClass|ledc|pm_"),
    ("C/C++ library", r"std::|__cxx|operator|^_|printf|scanf|strto|mem|str|malloc|free|qsort|__"),
]
FLASH = set("tTrRwWvV")
RAM = set("dDbBsS")
flash, ram = collections.Counter(), collections.Counter()
syms = []
ramSyms = []
for line in out.splitlines():
    m = re.match(r"^[0-9a-f]+ ([0-9a-f]+) (\w) (.+)$", line)
    if not m:
        continue
    size, kind, name = int(m.group(1), 16), m.group(2), m.group(3)
    group = next((g for g, rx in GROUPS if re.search(rx, name)), "Other")
    if kind in FLASH:
        flash[group] += size
        syms.append((size, group, name))
    elif kind in RAM:
        ram[group] += size
        ramSyms.append((size, group, name))

print(f"Flash by part (code and constants), {sum(flash.values()) / 1024:.0f} KB named:")
for g, n in flash.most_common():
    print(f"  {n / 1024:8.1f} KB  {g}")
print(f"Static RAM by part, {sum(ram.values()) / 1024:.0f} KB named:")
for g, n in ram.most_common(12):
    print(f"  {n / 1024:8.1f} KB  {g}")
print(f"Largest {top} symbols in flash:")
for size, group, name in sorted(syms, reverse=True)[:top]:
    print(f"  {size / 1024:7.1f} KB  [{group}] {name[:110]}")
print("Largest 25 static RAM users:")
for size, group, name in sorted(ramSyms, reverse=True)[:25]:
    print(f"  {size / 1024:7.1f} KB  [{group}] {name[:110]}")
