// Which releases the updater offers.
#include "PagerOtaDate.h"
#include <assert.h>
#include <stdio.h>
using namespace pagerui;

int main()
{
    assert(isoTime("1970-01-01T00:00:00Z") == 0);
    assert(isoTime("2000-02-29T12:00:00Z") == 951825600);
    assert(isoTime("2026-01-01T00:00:00Z") == 1767225600);
    assert(isoTime("2026-12-31T23:59:59Z") == 1798761599);
    assert(!isoTime("") && !isoTime(nullptr) && !isoTime("yesterday") && !isoTime("2026-13-01T00:00:00Z"));

    const int64_t running = isoTime("2026-12-22T18:00:00Z");
    assert(releaseIsNewer("2026-12-22T18:00:01Z", running));
    assert(!releaseIsNewer("2026-12-22T18:00:00Z", running)); // the same commit
    assert(!releaseIsNewer("2026-12-09T08:00:00Z", running)); // a test build is not put back
    assert(releaseIsNewer("", running) && releaseIsNewer("2026-12-09T08:00:00Z", 0)); // unknown: offered
    puts("ota checks passed");
    return 0;
}
