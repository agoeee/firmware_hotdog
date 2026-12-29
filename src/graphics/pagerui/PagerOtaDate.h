// Whether a release is newer than the firmware running. Kept apart so the PC tests can check it.
#pragma once
#include <stdint.h>
#include <stdio.h>

namespace pagerui
{
// "2026-12-22T18:04:05Z" as seconds since 1970; 0 if it is not a date
inline int64_t isoTime(const char *s)
{
    int y, mo, d, h, mi, sec;
    if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &sec) != 6 || y < 1970 || mo < 1 || mo > 12 || d < 1 ||
        d > 31)
        return 0;
    // Days since 1970, with the year counted from March so a leap day comes last
    y -= mo <= 2;
    const int era = y / 400, yoe = y - era * 400;
    const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t days = (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * 86400 + h * 3600 + mi * 60 + sec;
}

// Both are commit times: GitHub gives a release the date of the commit it was made from. If either is
// unknown the release is offered, so a pager is never stuck on what it has.
inline bool releaseIsNewer(const char *releaseDate, int64_t runningCommit)
{
    const int64_t release = isoTime(releaseDate);
    return !release || runningCommit <= 0 || release > runningCommit;
}
} // namespace pagerui
