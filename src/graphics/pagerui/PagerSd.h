// The SD card as a place for backups and exports: settings with keys and channels, and chat history as text.
#pragma once
#if defined(PAGER_UI)
#include <stddef.h>

// Saves the settings backup (config, modules, channels, owner, keys) to /meshdog/backup.proto on the card.
bool pagerSdBackup(char *note, size_t n);
// Copies /meshdog/backup.proto from the card to the internal backup; the caller then restores that one.
bool pagerSdRestore(char *note, size_t n);
// Writes every chat as text to /meshdog/chats.txt.
bool pagerSdExportChats(char *note, size_t n);
#endif
