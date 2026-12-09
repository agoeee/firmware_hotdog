// Joining a channel by tapping an NFC tag that holds a Meshtastic channel link (the ST25R3916 reader).
#pragma once
#include <stddef.h>

// Powers the reader and looks for a tag for 30 seconds. Calling it again while it looks stops it.
// note says what happened. The reader is off at all other times.
bool pagerNfcStart(char *note, size_t n);
// True while looking. Call pagerNfcPoll every UI pass then: it runs the reader, and returns true once
// finished, with note saying how ("Added channel Hiking", "No tag found"...).
bool pagerNfcBusy();
bool pagerNfcPoll(char *note, size_t n);
// For the progress bar while looking: a label, how far through the 30 seconds, and seconds left.
void pagerNfcStatus(char *label, size_t n, int &percent, int &secondsLeft);
// Stops looking and powers the reader off (the screen going dark does this).
void pagerNfcStop();
