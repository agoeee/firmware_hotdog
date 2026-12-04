// Starts the T-LoRa Pager UI. Call after modules and the input broker are set up, before the radio.
#pragma once

#if defined(PAGER_UI)
void setupPagerUi();
// Draws the boot screen with a status line; safe to call repeatedly until setupPagerUi().
void showPagerBootStatus(const char *status);
#endif
