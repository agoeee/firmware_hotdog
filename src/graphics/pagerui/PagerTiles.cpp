// Reads map tiles from the SD card. Kept apart from the drawing code on purpose: including SD.h
// ahead of LovyanGFX changes its class layout in that file only.
#include "configuration.h"

#if defined(PAGER_UI) && defined(HAS_SDCARD)
#include "PagerSd.h"
#include "PagerTiles.h"
#include "SPILock.h"
#include <SD.h>

bool pagerReadTile(int z, int x, int y, uint8_t *buf, size_t cap, size_t *len, bool *png)
{
    static const char *const exts[] = {"png", "jpg"};
    if (!pagerSdCardReady()) // mounts a card put in after start
        return false;
    concurrency::LockGuard guard(spiLock); // the card shares its bus with the radio and the display
    if (SD.cardType() == CARD_NONE)
        return false;
    for (int e = 0; e < 2; e++) {
        char path[48];
        snprintf(path, sizeof(path), "/tiles/%d/%d/%d.%s", z, x, y, exts[e]);
        File f = SD.open(path, FILE_READ);
        if (!f)
            continue;
        const size_t size = f.size();
        bool ok = false;
        if (size && size <= cap) {
            *len = f.read(buf, size);
            *png = e == 0;
            ok = *len == size;
        }
        f.close();
        return ok;
    }
    return false;
}
#endif
