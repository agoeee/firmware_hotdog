// Applies MeshDog settings through the same admin messages the phone apps send.
#pragma once
#if defined(PAGER_UI)
#include "PagerSettings.h"

pagerui::SettingsBackend &pagerSettingsBackend();
// Hands an admin message to this node as if a phone sent it. False if it does not fit a packet.
bool pagerSendAdmin(const meshtastic_AdminMessage &m);
#endif
