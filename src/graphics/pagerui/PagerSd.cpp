// Kept apart from the rest of the UI: including SD.h next to the firmware's FS headers clashes.
#include "configuration.h"

#if defined(PAGER_UI)
#include "FSCommon.h" // defines FSCom, which the check below needs (without it all of this compiled out)
#include "PagerSd.h"
#include <stdio.h>
#include <string.h>

#if defined(HAS_SDCARD) && defined(FSCom)
#include "GPSStatus.h"
#include "NodeDB.h"
#include "PagerChatBackend.h"
#include "SPILock.h"
#include "gps/RTC.h"
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <new>
#include <time.h>

namespace
{
const char *const DIR = "/meshdog";
const char *const BACKUP = "/meshdog/backup.proto";
const char *const BACKUP_NEW = "/meshdog/backup.new"; // being written, until it has been checked
const char *const CHATS = "/meshdog/chats.txt";
const char *const COVERAGE = "/meshdog/coverage.csv";

// Mounts the card if it is not: one put in after start, or one the start-up mount missed (that runs at
// the variant's 75 MHz, more than cards manage in SPI mode over these pins). Tries a speed cards handle,
// then a slow one; at most every 3 s while there is none, as a try takes a moment.
bool mount()
{
    static bool ours = false; // mounted here at a speed that reads reliably (the start-up one may not)
    if (ours && SD.cardType() != CARD_NONE)
        return true;
    static uint32_t triedAt = 0;
    static bool tried = false;
    if (tried && millis() - triedAt < 3000)
        return false;
    tried = true;
    triedAt = millis();
    static const uint32_t speeds[] = {20000000, 4000000};
    concurrency::LockGuard g(spiLock);
    for (uint32_t hz : speeds) {
        SD.end();
        if (SD.begin(SDCARD_CS, SPI, hz) && SD.cardType() != CARD_NONE) {
            ours = true;
            LOG_INFO("MeshDog: SD card mounted at %u MHz, %u MB", (unsigned)(hz / 1000000),
                     (unsigned)(SD.cardSize() / (1024 * 1024)));
            return true;
        }
    }
    LOG_INFO("MeshDog: no SD card (or not FAT formatted)");
    return false;
}

bool cardPresent(char *note, size_t n)
{
    if (!mount()) {
        snprintf(note, n, "no SD card found (FAT32?)");
        return false;
    }
    return true;
}

// Copies a file in chunks; the caller holds the SPI lock (card and flash share it)
template <class From, class To> bool copyFile(From &from, To &to)
{
    static uint8_t buf[1024];
    size_t got;
    while ((got = from.read(buf, sizeof(buf))) > 0)
        if (to.write(buf, got) != got)
            return false;
    return true;
}

// Whether two open files hold the same bytes; the caller holds the SPI lock
template <class A, class B> bool sameContent(A &a, B &b)
{
    if (!a.size() || a.size() != b.size() || !a.seek(0) || !b.seek(0))
        return false;
    static uint8_t x[512], y[512];
    size_t left = a.size();
    while (left) {
        const size_t n = left < sizeof(x) ? left : sizeof(x);
        if (a.read(x, n) != n || b.read(y, n) != n || memcmp(x, y, n) != 0)
            return false;
        left -= n;
    }
    return true;
}

// FAT cannot rename over a file, so a power cut between removing the old backup and renaming the new one
// leaves only the new one: put it in place. False if that fails. The caller holds the SPI lock.
bool finishSwap()
{
    return SD.exists(BACKUP) || !SD.exists(BACKUP_NEW) || SD.rename(BACKUP_NEW, BACKUP);
}
} // namespace

bool pagerSdBackup(char *note, size_t n)
{
    if (!cardPresent(note, n))
        return false;
    // The firmware's own backup to flash first, then a copy of it on the card
    if (!nodeDB->backupPreferences(meshtastic_AdminMessage_BackupLocation_FLASH)) {
        snprintf(note, n, "backup failed");
        return false;
    }
    concurrency::LockGuard g(spiLock);
    File in = FSCom.open(backupFileName, FILE_O_READ);
    SD.mkdir(DIR);
    // The backup already on the card stays until the new one is written and reads back the same
    bool ok = in && finishSwap();
    if (ok) {
        File out = SD.open(BACKUP_NEW, FILE_WRITE);
        ok = out && copyFile(in, out);
        if (out)
            out.close();
    }
    if (ok) {
        File check = SD.open(BACKUP_NEW, FILE_READ);
        ok = check && sameContent(in, check);
        if (check)
            check.close();
    }
    if (in)
        in.close();
    if (ok) {
        SD.remove(BACKUP);
        ok = SD.rename(BACKUP_NEW, BACKUP);
    }
    snprintf(note, n, ok ? "saved to SD - it holds your keys, keep it safe" : "could not write the SD card");
    return ok;
}

bool pagerSdRestore(char *note, size_t n)
{
    if (!cardPresent(note, n))
        return false;
    static const char *const TMP = "/backups/sd_restore.tmp";
    bool copied;
    {
        concurrency::LockGuard g(spiLock);
        finishSwap();
        File in = SD.open(BACKUP, FILE_READ);
        if (!in) {
            snprintf(note, n, "no backup on the SD card");
            return false;
        }
        FSCom.mkdir("/backups");
        File out = FSCom.open(TMP, FILE_O_WRITE);
        copied = out && in.size() > 0 && copyFile(in, out);
        in.close();
        if (out)
            out.close();
    }
    // Only a copy that decodes replaces the internal backup, so a bad card leaves the one in flash alone
    bool valid = false;
    if (copied) {
        void *mem = heap_caps_malloc(sizeof(meshtastic_BackupPreferences), MALLOC_CAP_SPIRAM);
        if (mem) {
            auto *b = new (mem) meshtastic_BackupPreferences(meshtastic_BackupPreferences_init_zero);
            valid = nodeDB->loadProto(TMP, meshtastic_BackupPreferences_size, sizeof(meshtastic_BackupPreferences),
                                      &meshtastic_BackupPreferences_msg, b) == LoadFileResult::LOAD_SUCCESS &&
                    b->has_config && b->has_channels;
            heap_caps_free(mem);
        }
    }
    concurrency::LockGuard g(spiLock);
    if (valid) {
        FSCom.remove(backupFileName);
        valid = FSCom.rename(TMP, backupFileName);
    } else {
        FSCom.remove(TMP);
    }
    snprintf(note, n,
             valid    ? "restoring - restarts"
             : copied ? "the backup on the card is damaged"
                      : "could not read the backup");
    return valid;
}

bool pagerSdExportChats(char *note, size_t n)
{
    if (!cardPresent(note, n))
        return false;
    pagerui::ChatStore &store = pagerChatStore();
    pagerui::ChatBackend &chats = pagerChatBackend();
    // Local time for the stamps: the firmware keeps UTC and the zone apart
    const uint32_t utc = getValidTime(RTCQualityDevice, false), local = getValidTime(RTCQualityDevice, true);
    const int64_t offset = (int64_t)local - (int64_t)utc;
    File out;
    {
        concurrency::LockGuard g(spiLock);
        SD.mkdir(DIR);
        SD.remove(CHATS);
        out = SD.open(CHATS, FILE_WRITE);
    }
    if (!out) {
        snprintf(note, n, "could not write the SD card");
        return false;
    }
    char line[400], when[24], where[48], who[48], sn[8];
    int written = 0;
    bool full = false;
    for (int i = 0; i < store.count() && !full; i++) {
        const pagerui::ChatMsg &m = store.at(i);
        if (m.time) {
            const time_t t = (time_t)((int64_t)m.time + offset);
            struct tm parts;
            gmtime_r(&t, &parts);
            strftime(when, sizeof(when), "%Y-%m-%d %H:%M", &parts);
        } else {
            snprintf(when, sizeof(when), "(time unknown)  ");
        }
        if (m.peer) {
            char ln[40] = "";
            sn[0] = 0;
            chats.nodeName(m.peer, sn, sizeof(sn), ln, sizeof(ln));
            snprintf(where, sizeof(where), "DM %s", ln[0] ? ln : sn);
        } else {
            char ch[24] = "";
            chats.channelName(m.channel, ch, sizeof(ch));
            snprintf(where, sizeof(where), "#%s", ch[0] ? ch : "channel");
        }
        if (m.flags & pagerui::MSG_MINE) {
            snprintf(who, sizeof(who), "me");
        } else {
            char ln[40] = "";
            sn[0] = 0;
            chats.nodeName(m.from, sn, sizeof(sn), ln, sizeof(ln));
            snprintf(who, sizeof(who), "%s", ln[0] ? ln : sn[0] ? sn : "?");
        }
        const int len = snprintf(line, sizeof(line), "%s  %s  %s: %s\n", when, where, who, m.text);
        concurrency::LockGuard g(spiLock);
        const size_t size = len < (int)sizeof(line) ? len : (int)sizeof(line) - 1;
        full = out.write((const uint8_t *)line, size) != size;
        written += !full;
    }
    {
        concurrency::LockGuard g(spiLock);
        out.close();
    }
    snprintf(note, n, full ? "SD card full or gone: %d messages saved" : "%d messages saved to chats.txt", written);
    return !full;
}

bool pagerSdCardReady()
{
    return mount();
}

int pagerSdCoverageRow(uint32_t from, uint8_t relay, int hops, float snr, int rssi)
{
    if (!mount())
        return -1;
    if (!gpsStatus || (!gpsStatus->getLatitude() && !gpsStatus->getLongitude()))
        return 0;
    const uint32_t local = getValidTime(RTCQualityDevice, true);
    char when[24] = "";
    if (local) {
        const time_t t = (time_t)local;
        struct tm parts;
        gmtime_r(&t, &parts);
        strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &parts);
    }
    const uint32_t lastFix = gpsStatus->getLastFixMillis();
    const long fixAge = lastFix ? (long)((millis() - lastFix) / 1000) : -1;
    char name[40] = "", sn[8] = "";
    pagerChatBackend().nodeName(from, sn, sizeof(sn), name, sizeof(name));
    for (char *c = name; *c; c++) // keep the CSV columns intact
        if (*c == ',' || *c == '"' || *c == '\n')
            *c = ' ';
    char via[8];
    if (hops == 0)
        snprintf(via, sizeof(via), "direct");
    else if (relay)
        snprintf(via, sizeof(via), "..%02x", relay);
    else
        snprintf(via, sizeof(via), "?");
    char row[200];
    const int len = snprintf(row, sizeof(row), "%s,%.6f,%.6f,%ld,!%08x,%s,%s,%d,%.2f,%d,%ld\n", when,
                             gpsStatus->getLatitude() * 1e-7, gpsStatus->getLongitude() * 1e-7, (long)gpsStatus->getAltitude(),
                             (unsigned)from, name, via, hops, snr, rssi, fixAge);
    // One append per packet, the bus held for it: the folder and header are seen to once per recording
    static bool started = false;
    concurrency::LockGuard g(spiLock);
    if (!started) {
        SD.mkdir(DIR);
        if (!SD.exists(COVERAGE)) {
            File h = SD.open(COVERAGE, FILE_WRITE);
            if (h) {
                h.print("time,lat,lon,alt_m,node,name,via,hops,snr_db,rssi_dbm,fix_age_s\n");
                h.close();
            }
        }
    }
    File f = SD.open(COVERAGE, FILE_APPEND);
    started = f && f.write((const uint8_t *)row, len < (int)sizeof(row) ? len : (int)sizeof(row) - 1) > 0;
    if (f)
        f.close();
    return started ? 1 : -1;
}

#else
bool pagerSdBackup(char *note, size_t n)
{
    snprintf(note, n, "no SD card support");
    return false;
}
bool pagerSdRestore(char *note, size_t n)
{
    return pagerSdBackup(note, n);
}
bool pagerSdExportChats(char *note, size_t n)
{
    return pagerSdBackup(note, n);
}
bool pagerSdCardReady()
{
    return false;
}
int pagerSdCoverageRow(uint32_t, uint8_t, int, float, int)
{
    return -1;
}
#endif
#endif
