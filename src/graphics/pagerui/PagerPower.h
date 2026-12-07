// The pager's hardware around the screen: CPU speed, keyboard backlight and the haptic motor.
#pragma once
#if defined(PAGER_UI)
#include <stdbool.h>

// The screen lit (true) or dark (false). Dark: CPU down to 80 MHz unless WiFi needs full speed, keyboard
// backlight off. Lit: full speed, backlight back as it was.
void pagerPowerScreen(bool lit, bool recheck = false); // recheck: only the CPU speed, e.g. WiFi came on
// A buzz for an incoming message, following the device's buzzer mode; dm: a direct message.
void pagerHapticMessage(bool dm);
#endif
