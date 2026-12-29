// The firmware side of MeshDog's chats and signal bars.
#pragma once
#if defined(PAGER_UI)
#include "PagerChat.h"
#include "PagerHunt.h"
#include "meshtastic/mesh.pb.h"

pagerui::ChatStore &pagerChatStore(); // created and loaded from flash on first use
pagerui::ChatBackend &pagerChatBackend();
void pagerChatReceived(const meshtastic_MeshPacket &p); // a text message for us or a channel
void pagerChatService(uint32_t nowMs);                  // call often: saves history once changes settle
void pagerChatFlush();                                  // save now, before power goes
void pagerChatStopSaving();                             // a factory reset is wiping flash: write nothing more
uint32_t pagerChatSaves();                              // history writes since boot
// Bars (1-4) for how well the radio hears the mesh lately, or -1 if nothing heard. Optionally the last SNR and RSSI.
int pagerSignalBars(float *snr = nullptr, int *rssi = nullptr);
// Every packet heard over the radio lately, for the Signal Hunt screen.
pagerui::HuntLog &pagerHuntLog();
#endif
