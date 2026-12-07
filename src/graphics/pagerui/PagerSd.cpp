// Kept apart from the rest of the UI: including SD.h next to the firmware's FS headers clashes.
#include "configuration.h"

#if defined(PAGER_UI)
#include "PagerSd.h"
#include <stdio.h>

#if defined(HAS_SDCARD) && defined(FSCom)
#include "FSCommon.h"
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
const char *const CHATS = "/meshdog/chats.txt";

bool cardPresent(char *note, size_t n)
{
    if (SD.cardType() == CARD_NONE) { // put in after start: mount it now
        concurrency::LockGuard g(spiLock);
        SD.end();
        SD.begin(SDCARD_CS, SPI, SD_SPI_FREQUENCY);
    }
    if (SD.cardType() == CARD_NONE) {
        snprintf(note, n, "no SD card");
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
    SD.remove(BACKUP);
    File out = SD.open(BACKUP, FILE_WRITE);
    const bool ok = in && out && copyFile(in, out);
    if (in)
        in.close();
    if (out)
        out.close();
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
    snprintf(note, n, valid ? "restoring - restarts" : copied ? "the backup on the card is damaged" : "could not read the backup");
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
    for (int i = 0; i < store.count(); i++) {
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
        out.write((const uint8_t *)line, len < (int)sizeof(line) ? len : (int)sizeof(line) - 1);
        written++;
    }
    {
        concurrency::LockGuard g(spiLock);
        out.close();
    }
    snprintf(note, n, "%d messages saved to chats.txt", written);
    return true;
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
#endif
#endif
