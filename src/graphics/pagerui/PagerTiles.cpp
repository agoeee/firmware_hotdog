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
    // The card shares its bus with the radio and the display: hold it for 4 KB at a time, not a whole tile
    for (int e = 0; e < 2; e++) {
        char path[48];
        snprintf(path, sizeof(path), "/tiles/%d/%d/%d.%s", z, x, y, exts[e]);
        File f;
        size_t size = 0, got = 0;
        {
            concurrency::LockGuard guard(spiLock);
            if ((f = SD.open(path, FILE_READ)))
                size = f.size();
        }
        if (!f)
            continue;
        while (size <= cap && got < size) {
            concurrency::LockGuard guard(spiLock);
            const size_t r = f.read(buf + got, size - got < 4096 ? size - got : 4096);
            if (!r)
                break;
            got += r;
        }
        concurrency::LockGuard guard(spiLock);
        f.close();
        *len = got;
        *png = e == 0;
        return size && got == size;
    }
    return false;
}
#endif
