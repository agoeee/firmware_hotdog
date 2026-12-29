// Applies MeshDog settings through the same admin messages the phone apps send.
#pragma once
#if defined(PAGER_UI)
#include "PagerSettings.h"

pagerui::SettingsBackend &pagerSettingsBackend();
// Hands an admin message to this node as if a phone sent it. False if it does not fit a packet.
bool pagerSendAdmin(const meshtastic_AdminMessage &m);
void pagerLoadTheme();                    // the saved theme, or the hot dog; call once flash is mounted
void pagerStoreTheme(int id);             // switch theme now and remember it
uint8_t pagerBrightness();                // the remembered backlight level (loaded with the theme)
void pagerStoreBrightness(uint8_t level); // remember a new backlight level
void pagerStoreLargeText(bool on);        // switch large text now and remember it
#endif
