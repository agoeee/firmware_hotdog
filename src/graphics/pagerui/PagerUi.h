// Starts the T-LoRa Pager UI. Call after modules and the input broker are set up, before the radio.
#pragma once

#if defined(PAGER_UI)
#include <stdint.h>
void setupPagerUi();
// Call right after the input broker is created, before SystemCommands, so button shortcuts can be shown.
void pagerUiEarlyInput();
// Draws the boot screen with a status line; safe to call repeatedly until setupPagerUi().
void showPagerBootStatus(const char *status);
// Flushes chat history and darkens the panel; for sleep paths that skip notifyDeepSleep.
void pagerUiDeepSleep();
// The panel's write clock in MHz, settled by a self-test at start
uint32_t pagerPanelMhz();
// The motion sensor saw the device picked up (Display > Wake on tap or motion is on): light the screen.
void pagerUiMotionWake();

// The UI's own measurements over the last second, for the Diagnostics page
struct PagerStats {
    uint32_t fps, drawAvgUs, drawMaxUs, busMsPerSec, bytesPerSec, freeRam, minFreeRam, freePsram, stackLeft;
};
extern PagerStats pagerStats;
#endif
