// Chats and signal strength for MeshDog: sends and receives text, follows delivery receipts,
// keeps history in flash, and measures how well the radio hears the mesh.
#include "configuration.h"

#if defined(PAGER_UI)
#include "Channels.h"
#include "FSCommon.h"
#include "MeshRadio.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PagerChatBackend.h"
#include "PagerNodesBackend.h"
#include "PagerSd.h"
#include "PagerSettingsChoices.h"
#include "SPILock.h"
#include "SafeFile.h"
#include "SinglePortModule.h"
#include "gps/RTC.h"
#include "main.h"
#include "mesh-pb-constants.h"
#include "meshUtils.h"
#include "modules/AdminModule.h"
#include <esp_heap_caps.h>
#include <new>
#include <string.h>
#include <time.h>

namespace
{
using pagerui::ChatMsg;
using pagerui::Conversation;

const char *const HISTORY_FILE = "/prefs/meshdog_chats.bin";
const char *const JOURNAL_FILE = "/prefs/meshdog_chats.log"; // changes since the history file was written
constexpr size_t JOURNAL_MAX = 16 * 1024;                    // then the history is written whole again
size_t journalSize = 0;
constexpr uint32_t SAVE_AFTER_MS = 10000;            // let a burst of changes settle before writing flash
constexpr uint32_t SIGNAL_STALE_MS = 15 * 60 * 1000; // nothing heard for this long: no bars

pagerui::ChatStore *store;
uint32_t savedVersion = 0, changedVersion = 0, changedAt = 0;
uint8_t *saveBuffer;
bool wiped = false; // a reset cleared flash and a restart is coming: write nothing more

// Signal: link margin of recent packets heard over the radio, averaged
float marginAvg = 0;
int rssiAvg = 0;
uint32_t lastHeardMs = 0;
bool heardAny = false;
float lastSnr = 0;
int lastRssi = 0;

// The decode limit for the spreading factor in use (Semtech's figures, 2.5 dB per step)
float snrFloor()
{
    uint8_t sf = (uint8_t)config.lora.spread_factor;
    if (config.lora.use_preset) {
        float bw;
        uint8_t cr;
        modemPresetToParams(config.lora.modem_preset, false, bw, sf, cr);
    }
    if (sf < 5 || sf > 12)
        sf = 11;
    return -2.5f * (sf - 4);
}

pagerui::HuntLog *huntLog;

// Notes a packet for Signal Hunt: who transmitted it (the sender if direct, else the relay) and how it arrived
void huntHeard(const meshtastic_MeshPacket &p)
{
    pagerui::HuntSample s;
    s.at = millis();
    s.from = p.from;
    s.snr = p.rx_snr;
    s.rssi = (int16_t)p.rx_rssi;
    s.hops = p.hop_start && p.hop_start >= p.hop_limit ? (int8_t)(p.hop_start - p.hop_limit) : -1;
    s.tx = p.relay_node ? p.relay_node : s.hops == 0 ? (uint8_t)(p.from & 0xFF) : 0;
    pagerui::HuntLog &log = pagerHuntLog();
    log.floor = snrFloor();
    log.add(s);
    if (log.recording) { // coverage logging: this packet, where we stood when it arrived
        const int r = pagerSdCoverageRow(p.from, s.tx, s.hops, s.snr, s.rssi);
        if (r < 0) { // no card, or it was pulled: recording needs one, so it stops
            log.recording = false;
            log.cardMissing = true;
        }
        log.waitingForFix = r == 0;
        if (r > 0)
            log.logged++;
    }
}

// A traceroute answer: how well the far end heard us, and we heard the hop before us
void huntTraceReply(const meshtastic_MeshPacket &p)
{
    meshtastic_RouteDiscovery r = meshtastic_RouteDiscovery_init_zero;
    if (!pb_decode_from_bytes(p.decoded.payload.bytes, p.decoded.payload.size, &meshtastic_RouteDiscovery_msg, &r))
        return;
    pagerui::HuntPing ping;
    ping.num = p.from;
    ping.at = millis();
    ping.hopsOut = r.route_count;
    ping.hopsBack = r.route_back_count;
    ping.down = p.rx_snr;
    if (r.route_count < r.snr_towards_count && r.snr_towards[r.route_count] != INT8_MIN) {
        ping.up = r.snr_towards[r.route_count] / 4.0f;
        ping.hasUp = true;
    }
    pagerHuntLog().ping(ping);
}

void heard(float snr, int rssi)
{
    const float margin = snr - snrFloor();
    if (!heardAny || millis() - lastHeardMs > SIGNAL_STALE_MS) {
        marginAvg = margin;
        rssiAvg = rssi;
    } else {
        marginAvg = marginAvg * 0.6f + margin * 0.4f; // about the last four packets
        rssiAvg = (rssiAvg * 6 + rssi * 4) / 10;
    }
    heardAny = true;
    lastHeardMs = millis();
    lastSnr = snr;
    lastRssi = rssi;
}

// A receipt can arrive inside sendToMesh() (an immediate refusal), before the message is stored
struct EarlyReceipt {
    uint32_t id;
    uint8_t status, reason;
};
EarlyReceipt early[4];
int earlyNext = 0;

void applyReceipt(ChatMsg &m, uint8_t status, uint8_t reason)
{
    if (m.status == pagerui::MSG_DELIVERED)
        return; // already final
    m.status = status;
    m.reason = reason;
    store->touch(m);
}

class MeshDogModule : public SinglePortModule
{
  public:
    MeshDogModule() : SinglePortModule("MeshDog", meshtastic_PortNum_TEXT_MESSAGE_APP)
    {
        // See packets passing between other nodes and on channels we cannot read, for the signal bars
        isPromiscuous = true;
        encryptedOk = true;
    }

    meshtastic_MeshPacket *allocText() { return allocDataPacket(); }

  protected:
    // Sees every packet: notes the signal of those heard over our radio, and wants only delivery receipts
    bool wantPacket(const meshtastic_MeshPacket *p) override
    {
        if (p->has_rx_rssi && !p->via_mqtt && !isFromUs(p)) {
            heard(p->rx_snr, p->rx_rssi);
            huntHeard(*p);
        }
        if (p->which_payload_variant == meshtastic_MeshPacket_decoded_tag &&
            p->decoded.portnum == meshtastic_PortNum_TRACEROUTE_APP && p->decoded.request_id && isToUs(p)) {
            pagerTraceReply(*p);
            if (!p->via_mqtt)
                huntTraceReply(*p);
        }
        return p->which_payload_variant == meshtastic_MeshPacket_decoded_tag &&
               p->decoded.portnum == meshtastic_PortNum_ROUTING_APP && p->decoded.request_id && isToUs(p);
    }

    ProcessMessage handleReceived(const meshtastic_MeshPacket &mp) override
    {
        if (!store)
            return ProcessMessage::CONTINUE;
        meshtastic_Routing r = meshtastic_Routing_init_default;
        if (!pb_decode_from_bytes(mp.decoded.payload.bytes, mp.decoded.payload.size, meshtastic_Routing_fields, &r))
            return ProcessMessage::CONTINUE;
        ChatMsg *m = store->find(mp.decoded.request_id, true);
        uint8_t status, reason = 0;
        if (r.which_variant == meshtastic_Routing_error_reason_tag && r.error_reason != meshtastic_Routing_Error_NONE) {
            status = pagerui::MSG_FAILED;
            reason = (uint8_t)r.error_reason;
        } else if ((m ? ((m->flags & pagerui::MSG_DM) && mp.from == m->peer) : mp.from != nodeDB->getNodeNum()) &&
                   mp.ack_proof_status != meshtastic_MeshPacket_AckProofStatus_ACK_PROOF_INVALID) {
            // A proof that fails to check means someone else forged the acknowledgement
            status = pagerui::MSG_DELIVERED;
        } else {
            status = pagerui::MSG_RELAYED; // a broadcast heard, or a DM passed on by a relay
        }
        if (m)
            applyReceipt(*m, status, reason);
        else // keep it for the message about to be stored
            early[earlyNext++ & 3] = EarlyReceipt{mp.decoded.request_id, status, reason};
        return ProcessMessage::CONTINUE;
    }
};

MeshDogModule *module;

struct ResetWatcher {
    int onAdmin(AdminModule_ObserverData *d)
    {
        const pb_size_t v = d->request->which_payload_variant;
        if (v == meshtastic_AdminMessage_factory_reset_config_tag || v == meshtastic_AdminMessage_factory_reset_device_tag)
            wiped = true;
        return 0;
    }
    CallbackObserver<ResetWatcher, AdminModule_ObserverData *> observer{this, &ResetWatcher::onAdmin};
};
ResetWatcher *resetWatcher;

// Never in ham mode: the router refuses to encrypt there, so asking for it would fail the message
bool sendsAsPki(const meshtastic_NodeInfoLite *node)
{
    return !owner.is_licensed && node && node->num != nodeDB->getNodeNum() && nodeInfoLiteHasUser(node) &&
           node->public_key.size == 32;
}

EarlyReceipt *findEarly(uint32_t id)
{
    for (auto &e : early)
        if (e.id && e.id == id)
            return &e;
    return nullptr;
}

// A message time and now, both in local time (the offset is local minus UTC now). Returns how many days
// ago the message was, or -1 if the clock is unset.
long localTimes(uint32_t t, struct tm &when, struct tm &today)
{
    const uint32_t utc = getValidTime(RTCQualityDevice), local = getValidTime(RTCQualityDevice, true);
    const time_t lt = (time_t)((int64_t)t + (int64_t)local - (int64_t)utc), ln = (time_t)local;
    gmtime_r(&lt, &when);
    gmtime_r(&ln, &today);
    return local ? (long)(ln / 86400) - (long)(lt / 86400) : -1;
}

class FirmwareChats : public pagerui::ChatBackend
{
  public:
    uint32_t ourNum() override { return nodeDB->getNodeNum(); }
    uint32_t now() override { return getValidTime(RTCQualityDevice); }

    void clock(uint32_t t, char *buf, size_t n) override
    {
        struct tm when, today;
        localTimes(t, when, today);
        char hm[12];
        if (config.display.use_12h_clock)
            snprintf(hm, sizeof(hm), "%d:%02d", when.tm_hour % 12 ? when.tm_hour % 12 : 12, when.tm_min);
        else
            snprintf(hm, sizeof(hm), "%02d:%02d", when.tm_hour, when.tm_min);
        if (when.tm_yday == today.tm_yday && when.tm_year == today.tm_year) {
            snprintf(buf, n, "%s", hm);
        } else {
            char day[8];
            strftime(day, sizeof(day), "%a", &when);
            snprintf(buf, n, "%s %s", day, hm);
        }
    }

    bool channelName(int index, char *buf, size_t n) override
    {
        if (index < 0 || index >= (int)channels.getNumChannels())
            return false;
        const meshtastic_Channel &ch = channels.getByIndex(index);
        if (index > 0 && ch.role == meshtastic_Channel_Role_DISABLED)
            return false;
        snprintf(buf, n, "%s", channels.getName(index));
        return true;
    }

    void day(uint32_t t, char *buf, size_t n) override
    {
        struct tm when, today;
        const long days = localTimes(t, when, today);
        if (days == 0)
            snprintf(buf, n, "Today");
        else if (days == 1)
            snprintf(buf, n, "Yesterday");
        else
            strftime(buf, n, "%a, %b %d", &when);
    }

    int contacts(pagerui::Contact *out, int max) override
    {
        int count = 0;
        const size_t total = nodeDB->getNumMeshNodes();
        for (size_t i = 0; i < total && count < max; i++) {
            const meshtastic_NodeInfoLite *node = nodeDB->getMeshNodeByIndex(i);
            if (!node || node->num == nodeDB->getNodeNum() ||
                (node->bitfield & (NODEINFO_BITFIELD_IS_IGNORED_MASK | NODEINFO_BITFIELD_IS_UNMESSAGABLE_MASK)))
                continue;
            pagerui::Contact &c = out[count++];
            c.num = node->num;
            snprintf(c.shortName, sizeof(c.shortName), "%s", node->short_name);
            snprintf(c.longName, sizeof(c.longName), "%s", node->long_name);
            c.favorite = (node->bitfield & NODEINFO_BITFIELD_IS_FAVORITE_MASK) != 0;
            c.lastHeard = node->last_heard;
        }
        // favourites first, then the most recently heard
        for (int i = 1; i < count; i++) {
            const pagerui::Contact c = out[i];
            int j = i - 1;
            while (j >= 0 &&
                   (out[j].favorite < c.favorite || (out[j].favorite == c.favorite && out[j].lastHeard < c.lastHeard))) {
                out[j + 1] = out[j];
                j--;
            }
            out[j + 1] = c;
        }
        return count;
    }

    bool nodeName(uint32_t num, char *sn, size_t sl, char *ln, size_t ll) override
    {
        sn[0] = ln[0] = 0;
        const meshtastic_NodeInfoLite *node = nodeDB->getMeshNode(num);
        if (!node)
            return false;
        snprintf(sn, sl, "%s", node->short_name);
        snprintf(ln, ll, "%s", node->long_name);
        return true;
    }

    uint32_t send(const Conversation &c, const char *text, char *why, size_t n) override
    {
        if (c.dm && config.device.role == meshtastic_Config_DeviceConfig_Role_TAK_TRACKER) {
            snprintf(why, n, "DMs are off in TAK Tracker mode");
            return 0;
        }
        const meshtastic_NodeInfoLite *node = c.dm ? nodeDB->getMeshNode(c.peer) : nullptr;
        if (c.dm && node && (node->bitfield & NODEINFO_BITFIELD_IS_UNMESSAGABLE_MASK)) {
            snprintf(why, n, "this node does not take messages");
            return 0;
        }
        meshtastic_MeshPacket *p = module ? module->allocText() : nullptr;
        if (!p) {
            snprintf(why, n, "no room to send right now");
            return 0;
        }
        p->to = c.dm ? c.peer : NODENUM_BROADCAST;
        p->channel = c.dm ? (node ? node->channel : 0) : c.channel;
        p->want_ack = true;
        p->decoded.dest = p->to;
        if (c.dm && sendsAsPki(node)) { // private, with the node's own key
            p->pki_encrypted = true;
            p->channel = 0;
        }
        const size_t len = strnlen(text, sizeof(p->decoded.payload.bytes));
        memcpy(p->decoded.payload.bytes, text, len);
        p->decoded.payload.size = len;
        const uint32_t id = p->id;
        const ErrorCode res = service->sendToMesh(p, RX_SRC_LOCAL, true); // true: the phone sees it too
        if (res != ERRNO_OK && res != ERRNO_SHOULD_RELEASE && !findEarly(id)) {
            snprintf(why, n, "could not send (error %d)", (int)res);
            return 0;
        }
        return id;
    }

    void stored(uint32_t id) override
    {
        EarlyReceipt *e = findEarly(id);
        ChatMsg *m = store ? store->find(id, true) : nullptr;
        if (e && m) {
            applyReceipt(*m, e->status, e->reason);
            e->id = 0;
        }
    }

    const char *failure(uint8_t reason) override
    {
        for (const auto &e : pagerui::C_ROUTING_ERROR)
            if (e.value == reason)
                return e.label;
        return "error";
    }
};

void load()
{
    concurrency::LockGuard g(spiLock);
    File f = FSCom.open(HISTORY_FILE, FILE_O_READ);
    if (f) {
        const size_t size = f.size();
        if (size && size <= store->serializedMax() && saveBuffer) {
            const size_t got = f.read(saveBuffer, size);
            if (got != size || !store->deserialize(saveBuffer, size)) {
                LOG_WARN("MeshDog: chat history unreadable, starting fresh");
                journalSize = JOURNAL_MAX + 1; // write it whole at the next save
            }
        }
        f.close();
    }
    File j = FSCom.open(JOURNAL_FILE, FILE_O_READ);
    if (j) {
        const size_t size = j.size();
        size_t used = 0;
        if (size <= JOURNAL_MAX && saveBuffer)
            used = store->replay(saveBuffer, j.read(saveBuffer, size));
        // A cut-off or damaged end would hide anything appended after it: write everything next time
        if (used != size)
            journalSize = JOURNAL_MAX + 1;
        else if (journalSize <= JOURNAL_MAX)
            journalSize = size;
        j.close();
    }
    savedVersion = changedVersion = store->version();
}

uint32_t saves = 0;

// Everything, replacing the history file; then the journal is no longer needed.
bool saveAll()
{
    store->nextGeneration(); // any journal left behind no longer applies
    const size_t n = store->serialize(saveBuffer, store->serializedMax());
    if (!n)
        return false;
    SafeFile f(HISTORY_FILE, true); // the old file stays until the new one is complete
    f.write(saveBuffer, n);
    if (!f.close()) {
        journalSize = JOURNAL_MAX + 1; // try a whole save again next time
        return false;
    }
    concurrency::LockGuard g(spiLock);
    // Appends must start a fresh journal; if the old one will not go, keep saving whole
    journalSize = !FSCom.exists(JOURNAL_FILE) || FSCom.remove(JOURNAL_FILE) ? 0 : JOURNAL_MAX + 1;
    return true;
}

// Only what changed, appended to the journal.
bool saveChanges()
{
    size_t n = 0;
    if (journalSize == 0) { // a new journal starts with the history's generation
        store->journalHeader(saveBuffer);
        n = pagerui::ChatStore::JOURNAL_HEADER;
    }
    const size_t changes = store->journal(saveBuffer + n, store->serializedMax() - n);
    if (!changes)
        return true;
    n += changes;
    concurrency::LockGuard g(spiLock);
    File f = FSCom.open(JOURNAL_FILE, "a");
    const size_t wrote = f ? f.write(saveBuffer, n) : 0;
    if (f)
        f.close();
    // A short write leaves a cut-off record that would hide every later one: save whole next time
    journalSize = wrote == n ? journalSize + n : JOURNAL_MAX + 1;
    return wrote == n;
}

void save()
{
    if (!saveBuffer || wiped)
        return;
    bool haveHistory;
    {
        concurrency::LockGuard g(spiLock);
        haveHistory = FSCom.exists(HISTORY_FILE);
    }
    const bool ok = haveHistory && journalSize + pagerui::ChatStore::JOURNAL_HEADER + store->unsavedSize() <= JOURNAL_MAX
                        ? saveChanges()
                        : saveAll();
    saves++;
    if (ok) {
        store->markSaved();
        savedVersion = store->version();
    } else {
        LOG_WARN("MeshDog: could not save chat history");
    }
}

} // namespace

pagerui::ChatStore &pagerChatStore()
{
    if (!store) {
        // The store and its save buffer are large, so they live in PSRAM
        void *mem = heap_caps_malloc(sizeof(pagerui::ChatStore), MALLOC_CAP_SPIRAM);
        store = mem ? new (mem) pagerui::ChatStore() : new pagerui::ChatStore();
        saveBuffer = (uint8_t *)heap_caps_malloc(store->serializedMax(), MALLOC_CAP_SPIRAM);
        module = new MeshDogModule();
        if (adminModule) {
            resetWatcher = new ResetWatcher();
            resetWatcher->observer.observe(adminModule);
        }
        load();
    }
    return *store;
}

pagerui::ChatBackend &pagerChatBackend()
{
    static FirmwareChats backend;
    return backend;
}

void pagerChatReceived(const meshtastic_MeshPacket &p)
{
    if (!store || isFromUs(&p))
        return;
    const bool dm = !isBroadcast(p.to) && isToUs(&p);
    ChatMsg m{};
    m.id = p.id;
    m.from = p.from;
    m.peer = dm ? p.from : 0;
    m.channel = p.channel;
    m.time = p.rx_time ? p.rx_time : getValidTime(RTCQualityDevice);
    m.status = pagerui::MSG_RECEIVED;
    m.flags = dm ? pagerui::MSG_DM : 0;
    const size_t len = p.decoded.payload.size < sizeof(m.text) - 1 ? p.decoded.payload.size : sizeof(m.text) - 1;
    memcpy(m.text, p.decoded.payload.bytes, len);
    m.text[len] = 0;
    m.len = (uint8_t)strlen(m.text);
    if (m.id && store->find(m.id, false)) // the same packet again, e.g. by another route
        return;
    store->add(m);
}

void pagerChatService(uint32_t nowMs)
{
    if (!store)
        return;
    if (store->version() != changedVersion) {
        changedVersion = store->version();
        changedAt = nowMs;
    }
    if (savedVersion != changedVersion && nowMs - changedAt >= SAVE_AFTER_MS) {
        save();
        changedAt = nowMs; // a save that failed waits its turn again instead of hammering the flash
    }
}

void pagerChatStopSaving()
{
    wiped = true;
}

uint32_t pagerChatSaves()
{
    return saves;
}

void pagerChatFlush()
{
    if (store && savedVersion != store->version())
        save();
}

pagerui::HuntLog &pagerHuntLog()
{
    if (!huntLog) { // PSRAM has room to spare
        void *mem = heap_caps_malloc(sizeof(pagerui::HuntLog), MALLOC_CAP_SPIRAM);
        huntLog = mem ? new (mem) pagerui::HuntLog() : new pagerui::HuntLog();
    }
    return *huntLog;
}

int pagerSignalBars(float *snr, int *rssi)
{
    if (!heardAny || millis() - lastHeardMs > SIGNAL_STALE_MS)
        return -1;
    if (snr)
        *snr = lastSnr;
    if (rssi)
        *rssi = lastRssi;
    return pagerui::signalBars(marginAvg, rssiAvg);
}
#endif
