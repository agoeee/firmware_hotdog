#include "configuration.h"

#if defined(PAGER_UI)
#include "NodeDB.h"
#include "PagerPower.h"
#include "input/cardKbI2cImpl.h"
#include "main.h"
#include <Arduino.h>
#if HAS_WIFI
#include "mesh/wifi/WiFiAPClient.h"
#endif

namespace
{
bool dark = false;
} // namespace

void pagerPowerScreen(bool lit, bool recheck)
{
    if (lit == !dark && !recheck)
        return;
    if (lit != !dark) {
        dark = !lit;
        // The keyboard light follows the screen, as it does with the standard UI (Screen tells the keyboard)
        if (cardKbI2cImpl)
            cardKbI2cImpl->toggleBacklight(lit);
    }
    // The UI is the only thing that needs 240 MHz; with the screen dark the mesh, Bluetooth and the
    // sensors run happily at 80 (the APB clock, and with it SPI, I2C and UART, stays at 80 MHz).
    // WiFi keeps full speed, as upstream does, for its stability.
    bool wifi = false;
#if HAS_WIFI
    wifi = isWifiAvailable();
#endif
    const uint32_t mhz = dark && !wifi ? 80 : 240;
    if (getCpuFrequencyMhz() != mhz)
        setCpuFrequencyMhz(mhz);
}

void pagerHapticMessage(bool dm)
{
#ifdef HAS_DRV2605
    const auto mode = config.device.buzzer_mode;
    const bool allowed = mode == meshtastic_Config_DeviceConfig_BuzzerMode_ALL_ENABLED ||
                         mode == meshtastic_Config_DeviceConfig_BuzzerMode_NOTIFICATIONS_ONLY ||
                         (mode == meshtastic_Config_DeviceConfig_BuzzerMode_DIRECT_MSG_ONLY && dm);
    // External notifications set to vibrate already buzz for messages; once is enough
    const auto &ext = moduleConfig.external_notification;
    if (!allowed || (ext.enabled && (ext.alert_message_vibra || ext.alert_bell_vibra)))
        return;
    drv.setWaveform(0, 14);        // strong buzz
    drv.setWaveform(1, 0x80 | 15); // 150 ms pause
    drv.setWaveform(2, 14);        // and again
    drv.setWaveform(3, 0);
    drv.go();
#else
    (void)dm;
#endif
}
#endif
