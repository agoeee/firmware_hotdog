// Starts the T-LoRa Pager UI. Call after modules and the input broker are set up, before the radio.
#pragma once

#if defined(PAGER_UI)
void setupPagerUi();
// Call right after the input broker is created, before SystemCommands, so button shortcuts can be shown.
void pagerUiEarlyInput();
// Draws the boot screen with a status line; safe to call repeatedly until setupPagerUi().
void showPagerBootStatus(const char *status);
// Flushes chat history and darkens the panel; for sleep paths that skip notifyDeepSleep.
void pagerUiDeepSleep();

// The UI's own measurements over the last second, for the Diagnostics page
struct PagerStats {
    uint32_t fps, drawAvgUs, drawMaxUs, busMsPerSec, bytesPerSec, freeRam, minFreeRam, freePsram, stackLeft;
};
extern PagerStats pagerStats;
#endif
