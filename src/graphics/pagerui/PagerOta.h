// Updating MeshDog over WiFi from the newest release on GitHub.
#pragma once
#if defined(PAGER_UI)
#include <stddef.h>
#include <stdint.h>

// Starts checking for, and if there is one installing, a newer release in the background (on core 0, so the
// mesh keeps running). Returns false, with a reason, if it cannot start (no WiFi, already running).
// checkOnly: says whether a newer release exists, without installing it.
bool pagerOtaStart(char *note, size_t n, bool checkOnly = false);
// While a check or update runs: true, with what it is doing ("downloading 42%"). done: it finished, and note
// says how; restart: a new version is installed and the pager should restart now.
// percent: how far the download is, -1 while checking (note then names the step).
bool pagerOtaStatus(char *note, size_t n, bool &done, bool &restart, int &percent);
// At boot: an update lands in the second firmware slot; this copies it back to the first, where USB flashing
// and the factory file expect the firmware, then restarts. Call early, with something on screen.
void pagerOtaFinishAtBoot(void (*status)(const char *));
// For the Update menu's Status row: what is running, or how the last check or update ended.
void pagerOtaDescribe(char *buf, size_t n);
#endif
