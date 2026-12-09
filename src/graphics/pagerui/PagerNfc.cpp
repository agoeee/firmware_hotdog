// The reader shares the SPI bus with the radio, panel and SD card, so every call into it takes spiLock.
// It runs on the UI thread (core 1, like everything else that touches the bus and the IO expander), and
// only while you are looking for a tag: powered off, with its interrupt detached, the rest of the time.
#include "configuration.h"

#if defined(PAGER_UI)
#include "PagerNfc.h"
#include <stdio.h>
#include <string.h>

#if defined(T_LORA_PAGER) && defined(NFC_CS) && defined(EXPANDS_NFC_EN)
#include "Channels.h"
#include "PagerAdmin.h"
#include "PagerNfcParse.h"
#include "SPILock.h"
#include "mesh-pb-constants.h"
#include "mesh/generated/meshtastic/apponly.pb.h"
#include PCA95X5_INC
#include <SPI.h>
#include <ndef_class.h>
#include <rfal_nfc.h>
#include <rfal_rfst25r3916.h>

extern PCA95X5_CLS io;

namespace
{
constexpr uint32_t LOOK_MS = 30000;

RfalRfST25R3916Class nfcHw(&SPI, NFC_CS, NFC_INT);
RfalNfcClass nfc(&nfcHw);
NdefClass ndef(&nfc);
rfalNfcDiscoverParam disc;

bool looking = false;
bool handled = false;
uint32_t startedAt = 0;
uint8_t message[1024]; // the tag's NDEF message
char result[72];

void onState(rfalNfcState st)
{
    if (st == RFAL_NFC_STATE_POLL_SELECT) { // more than one tag in the field: take the first
        rfalNfcDevice *list = nullptr;
        uint8_t count = 0;
        if (nfc.rfalNfcGetDevicesFound(&list, &count) == ST_ERR_NONE && count)
            nfc.rfalNfcSelect(0);
    } else if (st == RFAL_NFC_STATE_START_DISCOVERY) {
        handled = false;
    }
}

void powerOff()
{
    detachInterrupt(NFC_INT);
    io.digitalWrite(EXPANDS_NFC_EN, LOW);
    pinMode(NFC_CS, INPUT); // an unpowered chip must not be fed through its select line
    looking = false;
}

bool sameChannel(const meshtastic_ChannelSettings &a, const meshtastic_ChannelSettings &b)
{
    return !strcmp(a.name, b.name) && a.psk.size == b.psk.size && !memcmp(a.psk.bytes, b.psk.bytes, a.psk.size);
}

// Adds the channels in an encoded ChannelSet to free slots, never touching the primary channel or the
// radio settings (the phone apps' "Add", not "Replace"). Says what it did in result.
void join(const uint8_t *bytes, size_t len)
{
    static meshtastic_ChannelSet set; // static: too big for the UI thread's stack
    memset(&set, 0, sizeof(set));
    if (!pb_decode_from_bytes(bytes, len, &meshtastic_ChannelSet_msg, &set) || !set.settings_count) {
        snprintf(result, sizeof(result), "The link on this tag is damaged");
        return;
    }
    int added = 0, already = 0, skipped = 0, full = 0;
    const char *lastName = "";
    const int slots = channels.getNumChannels() < MAX_NUM_CHANNELS ? channels.getNumChannels() : MAX_NUM_CHANNELS;
    for (pb_size_t i = 0; i < set.settings_count; i++) {
        const meshtastic_ChannelSettings &s = set.settings[i];
        if (!s.name[0]) { // an unnamed channel is another mesh's main channel: it would only work as ours
            skipped++;
            continue;
        }
        int freeSlot = -1;
        bool have = false;
        for (int j = 0; j < slots && !have; j++) {
            const meshtastic_Channel &c = channels.getByIndex(j);
            if (c.role == meshtastic_Channel_Role_DISABLED) {
                if (freeSlot < 0 && j > 0)
                    freeSlot = j;
            } else if (sameChannel(c.settings, s)) {
                have = true;
            }
        }
        if (have) {
            already++;
            lastName = s.name;
            continue;
        }
        if (freeSlot < 0) {
            full++;
            continue;
        }
        static meshtastic_AdminMessage m;
        memset(&m, 0, sizeof(m));
        m.which_payload_variant = meshtastic_AdminMessage_set_channel_tag;
        m.set_channel.index = freeSlot;
        m.set_channel.role = meshtastic_Channel_Role_SECONDARY;
        m.set_channel.has_settings = true;
        m.set_channel.settings = s;
        if (pagerSendAdmin(m)) {
            added++;
            lastName = s.name;
        }
    }
    if (added == 1)
        snprintf(result, sizeof(result), "Added channel %s", lastName);
    else if (added > 1)
        snprintf(result, sizeof(result), "Added %d channels", added);
    else if (already)
        snprintf(result, sizeof(result), "You already have %s", lastName);
    else if (full)
        snprintf(result, sizeof(result), "No free channel slot: remove one first");
    else if (skipped)
        snprintf(result, sizeof(result), "Only another mesh's main channel on it");
    else
        snprintf(result, sizeof(result), "No channel added");
    if (added && full)
        snprintf(result + strlen(result), sizeof(result) - strlen(result), ", %d didn't fit", full);
    LOG_INFO("MeshDog NFC: %s", result);
}

// Reads the tag in the field and acts on it. Runs with spiLock held.
void readTag()
{
    rfalNfcDevice *dev = nullptr;
    ndefInfo info;
    uint32_t len = 0;
    if (nfc.rfalNfcGetActiveDevice(&dev) != ST_ERR_NONE || !dev || ndef.ndefPollerContextInitialization(dev) != ST_ERR_NONE ||
        ndef.ndefPollerNdefDetect(&info) != ST_ERR_NONE) {
        snprintf(result, sizeof(result), "This tag has nothing MeshDog can read");
        return;
    }
    if (ndef.ndefPollerReadRawMessage(message, sizeof(message), &len) != ST_ERR_NONE || !len) {
        snprintf(result, sizeof(result), "This tag is empty");
        return;
    }
    char uri[512];
    static uint8_t payload[512];
    if (!pagerui::ndefFirstUri(message, len, uri, sizeof(uri))) {
        snprintf(result, sizeof(result), "No link on this tag");
        return;
    }
    const int n = pagerui::channelUrlPayload(uri, payload, sizeof(payload));
    if (n <= 0) {
        snprintf(result, sizeof(result), "Not a Meshtastic channel link");
        return;
    }
    // Leave the bus before changing channels: that writes flash, which takes spiLock itself
    spiLock->unlock();
    join(payload, (size_t)n);
    spiLock->lock();
}
} // namespace

bool pagerNfcBusy()
{
    return looking;
}

void pagerNfcStop()
{
    if (!looking)
        return;
    {
        concurrency::LockGuard g(spiLock);
        nfc.rfalNfcDeactivate(false);
    }
    powerOff();
}

bool pagerNfcStart(char *note, size_t n)
{
    if (looking) {
        pagerNfcStop();
        snprintf(note, n, "Stopped looking for a tag");
        return false;
    }
    pinMode(NFC_CS, OUTPUT);
    digitalWrite(NFC_CS, HIGH);
    io.digitalWrite(EXPANDS_NFC_EN, HIGH);
    delay(10); // the reader's supply settles
    ReturnCode err;
    {
        concurrency::LockGuard g(spiLock);
        err = nfc.rfalNfcInitialize();
        if (err == ST_ERR_NONE) {
            memset(&disc, 0, sizeof(disc));
            disc.compMode = RFAL_COMPLIANCE_MODE_NFC;
            disc.techs2Find = RFAL_NFC_POLL_TECH_A | RFAL_NFC_POLL_TECH_B | RFAL_NFC_POLL_TECH_F | RFAL_NFC_POLL_TECH_V;
            disc.totalDuration = 1000;
            disc.devLimit = 1;
            disc.nfcfBR = RFAL_BR_212;
            disc.ap2pBR = RFAL_BR_424;
            disc.notifyCb = onState;
            disc.wakeupConfigDefault = true;
            err = nfc.rfalNfcDiscover(&disc);
        }
    }
    if (err != ST_ERR_NONE) {
        powerOff();
        LOG_WARN("MeshDog NFC: reader did not start (%d)", (int)err);
        snprintf(note, n, "NFC reader did not start (%d)", (int)err);
        return false;
    }
    looking = true;
    handled = false;
    startedAt = millis();
    result[0] = 0;
    snprintf(note, n, "Hold a tag to the pager");
    return true;
}

bool pagerNfcPoll(char *note, size_t n)
{
    if (!looking)
        return false;
    bool finished = false;
    {
        concurrency::LockGuard g(spiLock);
        nfc.rfalNfcWorker();
        const rfalNfcState st = nfc.rfalNfcGetState();
        if (st == RFAL_NFC_STATE_ACTIVATED && !handled) {
            handled = true;
            readTag();
            nfc.rfalNfcDeactivate(false);
            finished = true;
        } else if (st == RFAL_NFC_STATE_IDLE) {
            nfc.rfalNfcDiscover(&disc);
        }
        if (!finished && millis() - startedAt >= LOOK_MS) {
            snprintf(result, sizeof(result), "No tag found");
            nfc.rfalNfcDeactivate(false);
            finished = true;
        }
    }
    if (finished) {
        powerOff();
        snprintf(note, n, "%s", result);
    }
    return finished;
}

void pagerNfcStatus(char *label, size_t n, int &percent, int &secondsLeft)
{
    const uint32_t gone = millis() - startedAt;
    snprintf(label, n, "Hold an NFC tag to the pager");
    percent = gone >= LOOK_MS ? 100 : (int)(gone * 100 / LOOK_MS);
    secondsLeft = gone >= LOOK_MS ? 0 : (int)((LOOK_MS - gone + 999) / 1000);
}

#else
bool pagerNfcStart(char *note, size_t n)
{
    snprintf(note, n, "No NFC reader on this device");
    return false;
}
bool pagerNfcBusy()
{
    return false;
}
bool pagerNfcPoll(char *, size_t)
{
    return false;
}
void pagerNfcStatus(char *label, size_t n, int &percent, int &secondsLeft)
{
    snprintf(label, n, "No NFC");
    percent = secondsLeft = 0;
}
void pagerNfcStop() {}
#endif
#endif
