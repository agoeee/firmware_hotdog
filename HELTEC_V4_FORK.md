# Heltec V4 tuned fork

Based on meshtastic/firmware `develop` @ 4b86cf7 (2.8.4, 2026-12-06). Branch: `heltec-v4-tuned`.

## Build targets

| Env | What it is |
|---|---|
| `heltec-v4` | Stock OLED build plus the fixes below |
| `heltec-v4-hp` | High performance: everything in `heltec-v4`, plus 240 MHz locked CPU, `-O2`, 8 MHz LoRa SPI, LNA kept in circuit during MCU sleep |

```
pio run -e heltec-v4-hp
pio run -e heltec-v4-hp -t upload
```

`heltec-v4-hp` uses more current than stock. Use it on USB, mains or solar nodes.

## Changes

1. **V4.2 (GC1109) RSSI and noise floor read correctly.** The GC1109's 17 dB RX LNA is always in circuit, but upstream only subtracted LNA gain on the V4.3 (KCT8103L). Before this fix, V4.2 boards reported signals and noise ~17 dB hotter than other nodes. *(src/mesh/LoRaFEMInterface.*)*
2. **GC1109 FEM power guard.** The TX and RX paths now confirm the Vfem rail is on, as the V4.3 path already did. When the rail is already on, the check is a single pin read.
3. **`FEM_LNA_DURING_MCU_SLEEP`** (on in `-hp`). On V4.3, upstream forces the LNA into bypass while the MCU sleeps. With this flag, the LNA keeps the AUTO/config choice, so power-saving nodes keep about the same RX sensitivity asleep as awake.
4. **`HIGH_PERFORMANCE_CPU`** (on in `-hp`). Holds the rated 240 MHz clock instead of idling at 80 MHz. *(src/sleep.cpp)*
5. **`LORA_SPI_FREQUENCY`** (8 MHz in `-hp`, 4 MHz stock). Doubles the SPI clock to the SX1262, which is rated for 16 MHz, so packets are read out and staged for TX faster. *(src/mesh/RadioInterface.cpp)*
6. **Home screen: WiFi status and IP.** When WiFi is enabled, the Home screen shows `WiFi 192.168.x.x` once connected, or `connecting...`, `SSID not found` or `failed`. When WiFi is off, the layout stays stock. *(src/graphics/draw/UIRenderer.cpp)*

## Settings already at their safe maximum (left unchanged on purpose)

- **TX power:** with `tx_power = 0` (max), the measured FEM gain curve drives the SX1262 up to 21 dBm, for about 28 dBm out. Driving it harder only adds PA compression and harmonics. It does not add range.
- **RX:** boosted gain, the 0x8B5 sensitivity patch (re-applied after AGC resets) and LNA AUTO are all on by default.
- **Node store:** the 16 MB flash already gets the 250-node hot store.
- **Bluetooth:** already at the ESP32-S3's maximum +9 dBm. **WiFi:** already at the default 20 dBm maximum.
- **RX handling:** the dedicated RX readout task is already on for ESP32-S3.

## For a plugged-in node

Leave power saving **off** (Settings → Power). With it off, the radio and CPU never sleep, so the node never misses a packet.

## Biggest range gains (config and hardware, not firmware)

1. Antenna: a tuned 915 MHz antenna mounted high and clear does more than any firmware change.
2. Keep `fem_lna_mode = AUTO`. Force `ENABLED` only at quiet rural sites.
3. Every node in the mesh must use the same modem preset. Slower presets reach further but use more airtime.
4. Use ROUTER/REPEATER roles only on high, well-placed nodes.
