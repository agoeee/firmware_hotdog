// Map tiles from the SD card: /tiles/{z}/{x}/{y}.png or .jpg
#pragma once
#include <stddef.h>
#include <stdint.h>

// Reads one tile's file into buf. False if there is no card, no such tile, or it is bigger than cap.
bool pagerReadTile(int z, int x, int y, uint8_t *buf, size_t cap, size_t *len, bool *png);
