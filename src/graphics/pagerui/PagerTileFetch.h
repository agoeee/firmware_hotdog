// Downloading map tiles over WiFi to the SD card, for the map to use offline.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Starts fetching tiles around a point (lat/lon in degrees) seen at zoom z: that area, a little wider,
// from a few zooms out to a few in. Calling it again while it runs stops it. note says what happened.
bool pagerTilesStart(int z, double lat, double lon, char *note, size_t n);
// While fetching: true, with progress. done: it finished (note says how); the map should reload tiles.
// percent and detail ("120 of 840") while running; note is then a label for a progress bar.
bool pagerTilesStatus(char *note, size_t n, bool &done, int &percent, char *detail, size_t dn);
