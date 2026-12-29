#include "PagerChat.h"
#include "PagerNodes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
using namespace pagerui;
static lgfx::LGFX_Sprite c;
static int shots = 0;
static void shot(App &a, const char *name, uint32_t t)
{
    a.tick(t);
    a.drawFrame(c);
    a.tick(t + 1000);
    a.drawFrame(c);
    char p[64];
    snprintf(p, sizeof(p), "c_%02d_%s.ppm", shots++, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n480 222\n255\n");
    for (int y = 0; y < 222; y++)
        for (int x = 0; x < 480; x++) {
            auto px = c.readPixelRGB(x, y);
            uint8_t v[3] = {px.r, px.g, px.b};
            fwrite(v, 1, 3, f);
        }
    fclose(f);
}
struct Fake : ChatBackend {
    uint32_t nextId = 500, sent = 0;
    bool crowded = false; // a full node database, not the five below
    char lastText[256] = "";
    Conversation lastTo{};
    uint32_t ourNum() override { return 0xBA5E; }
    uint32_t now() override { return 1764800000; }
    void clock(uint32_t t, char *buf, size_t n) override
    {
        snprintf(buf, n, "%u:%02u", (unsigned)(t / 3600 % 12 + 1), (unsigned)(t / 60 % 60));
    }
    bool channelName(int i, char *buf, size_t n) override
    {
        if (i == 0)
            snprintf(buf, n, "LongFast");
        else if (i == 1)
            snprintf(buf, n, "Family");
        else
            return false;
        return true;
    }
    bool nodeName(uint32_t num, char *sn, size_t sl, char *ln, size_t ll) override
    {
        snprintf(sn, sl, "R%02u", (unsigned)(num % 100));
        snprintf(ln, ll, "Ridge Runner %u", (unsigned)(num % 100));
        return true;
    }
    uint32_t send(const Conversation &to, const char *text, char *why, size_t n) override
    {
        if (strstr(text, "fail")) {
            snprintf(why, n, "no room to send right now");
            return 0;
        }
        sent++;
        lastTo = to;
        snprintf(lastText, sizeof(lastText), "%s", text);
        return nextId++;
    }
    const char *failure(uint8_t r) override { return r == 3 ? "Timeout" : "error"; }
    void day(uint32_t t, char *buf, size_t n) override
    {
        snprintf(buf, n, "%s", t / 86400 == 1764800000 / 86400 ? "Today" : "Yesterday");
    }
    int contacts(Contact *out, int max) override
    {
        const char *names[] = {"Ridge Runner 3", "Fire Tower 2", "Mule Deer 6", "Summit Relay 4", "Trail Angel 5"};
        int n = 0;
        for (; crowded && n < 250 && n < max; n++) {
            out[n] = Contact{};
            out[n].num = 0x2000 + n;
            snprintf(out[n].shortName, sizeof(out[n].shortName), "N%03d", n);
            snprintf(out[n].longName, sizeof(out[n].longName), "Node %03d", n);
        }
        if (crowded)
            return n;
        for (int i = 0; i < 5 && n < max; i++, n++) {
            out[n] = Contact{};
            out[n].num = 0x1003 + i * 7;
            snprintf(out[n].shortName, sizeof(out[n].shortName), "%c%c%02d", names[i][0], names[i][1], i + 1);
            snprintf(out[n].longName, sizeof(out[n].longName), "%s", names[i]);
            out[n].favorite = i < 2;
            out[n].lastHeard = 1764800000 - 300 * (i + 1);
        }
        return n;
    }
};
static ChatMsg incoming(uint32_t id, uint32_t from, bool dm, uint8_t ch, const char *t, uint32_t time)
{
    ChatMsg m{};
    m.id = id;
    m.from = from;
    m.peer = dm ? from : 0;
    m.channel = ch;
    m.time = time;
    m.flags = dm ? MSG_DM : 0;
    m.len = (uint8_t)strlen(t);
    strcpy(m.text, t);
    return m;
}
int main()
{
    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    ChatStore store;
    Fake fake;
    Chats chats(store, fake);
    App a;
    a.chats = &chats;
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.clock, "9:41");
    a.model.battery = 64;
    a.model.signal = 3;

    store.add(incoming(1, 0x1001, false, 0, "anyone copy on the north side?", 1764790000));
    store.add(incoming(2, 0x1002, false, 0, "loud and clear from the fire tower", 1764790100));
    store.add(incoming(4, 0x1004, false, 1, "dinner at six", 1764795000));
    store.add(incoming(9, 0x1003, true, 0, "made it back down, thanks for the weather tip", 1764700000));
    store.add(incoming(3, 0x1003, true, 0,
                       "hey, are you heading up tomorrow? we could meet at the trailhead around seven if the weather holds",
                       1764799000));
    store.add(incoming(10, 0x1003, true, 0, "bring the big thermos", 1764799060));
    assert(store.unreadTotal() == 6);

    a.input(Key::Press);
    a.input(Key::Char, 'm');
    assert(a.screen() == Screen::Messages && !chats.inChat());
    shot(a, "list", 5000);
    assert(chats.conversations() == 3); // LongFast, Family, the DM
    // New message: above the conversations, a contact picker with favourites first, found by typing
    a.input(Key::Prev);
    a.input(Key::Press);
    assert(chats.picking() && chats.contactsShown() == 5);
    shot(a, "picker", 5500);
    a.input(Key::Char, 'f');
    a.input(Key::Char, 'i');
    assert(chats.contactsShown() == 1); // Fire Tower 2
    a.input(Key::Back);
    a.input(Key::Back);
    assert(chats.picking() && chats.contactsShown() == 5);
    a.input(Key::Back);
    assert(!chats.picking() && !chats.inChat());
    // a full node database: every node is there, and typing finds the last one
    fake.crowded = true;
    a.input(Key::Press);
    assert(chats.picking() && chats.contactsShown() == 250);
    for (const char *s = "249"; *s; s++)
        a.input(Key::Char, *s);
    assert(chats.contactsShown() == 1);
    a.input(Key::Cancel);
    fake.crowded = false;
    while (chats.picking())
        a.input(Key::Back);
    // the last conversation stays selectable once drawn (row 0 is "new message")
    a.input(Key::Next);
    a.input(Key::Next);
    a.input(Key::Next);
    a.tick(5600);
    a.drawFrame(c);
    assert(chats.selected() == chats.conversations());
    a.input(Key::Prev);
    a.input(Key::Prev); // back to the newest conversation
    // newest first: the DM
    a.input(Key::Press);
    assert(chats.inChat());
    assert(store.unreadTotal() == 3);
    shot(a, "dm", 6000);
    const char *reply = "yes! see you at seven";
    for (const char *p = reply; *p; p++)
        a.input(Key::Char, *p);
    shot(a, "typing", 7000);
    a.input(Key::Press);
    assert(fake.sent == 1 && fake.lastTo.dm && fake.lastTo.peer == 0x1003 && strcmp(fake.lastText, reply) == 0);
    assert(chats.draft()[0] == 0);
    ChatMsg *mine = store.find(500, true);
    assert(mine && mine->status == MSG_SENDING);
    shot(a, "sending", 8000);
    mine->status = MSG_DELIVERED;
    store.touch(*mine);
    shot(a, "delivered", 9000);
    // failure to send keeps the draft
    for (const char *p = "this will fail"; *p; p++)
        a.input(Key::Char, *p);
    a.input(Key::Press);
    assert(fake.sent == 1 && strcmp(chats.draft(), "this will fail") == 0 && strstr(chats.notice(), "no room"));
    for (int i = 0; i < 15; i++)
        a.input(Key::Back);
    assert(!chats.inChat() && a.screen() == Screen::Messages); // erased the draft, then went back
    // channel chat with a failed message: LongFast is after the DM and Family
    a.input(Key::Next);
    a.input(Key::Next);
    a.input(Key::Press);
    for (const char *p = "heading out now"; *p; p++)
        a.input(Key::Char, *p);
    a.input(Key::Press);
    ChatMsg *f = store.find(501, true);
    assert(f && !(f->flags & MSG_DM) && f->channel == 0);
    f->status = MSG_FAILED;
    f->reason = 3;
    store.touch(*f);
    shot(a, "channel", 10000);
    // the 200-byte limit
    for (int i = 0; i < 230; i++)
        a.input(Key::Char, 'x');
    assert(strlen(chats.draft()) == TEXT_MAX);
    shot(a, "limit", 11000);

    // a draft waits in its own conversation, and never turns up in another
    chats.openConversation(Conversation{false, 0, 0});
    assert(strlen(chats.draft()) == TEXT_MAX);
    chats.openConversation(Conversation{true, 0x1003, 0});
    assert(chats.draft()[0] == 0);

    // the day divider follows the user's own midnight, not UTC's (six hours ahead here)
    {
        struct Behind : Fake {
            int asked = 0;
            void day(uint32_t t, char *buf, size_t n) override
            {
                asked++;
                snprintf(buf, n, "day %u", (unsigned)((t - 6 * 3600) / 86400));
            }
        } behind;
        const uint32_t midnightUtc = 1764806400; // 18:00 local
        auto drawn = [&](uint32_t t1, uint32_t t2) {
            ChatStore s;
            s.add(incoming(1, 0x1001, false, 0, "before", t1));
            s.add(incoming(2, 0x1001, false, 0, "after", t2));
            Chats ch(s, behind);
            ch.openConversation(Conversation{false, 0, 0});
            behind.asked = 0;
            c.fillScreen(0);
            ch.draw(c, 1000);
            return behind.asked;
        };
        // each comparison asks twice; each divider drawn asks once more
        assert(drawn(midnightUtc - 300, midnightUtc + 300) == 3);                       // one evening: one divider
        assert(drawn(midnightUtc + 6 * 3600 - 300, midnightUtc + 6 * 3600 + 300) == 4); // over local midnight: two
    }

    // save and load keeps everything, and a message still sending is no longer waiting
    store.find(501, true)->status = MSG_SENDING;
    static uint8_t buf[200000];
    const size_t n = store.serialize(buf, store.serializedMax());
    assert(n > 0 && n < store.serializedMax());
    ChatStore back;
    assert(back.deserialize(buf, n));
    assert(back.count() == store.count());
    assert(strcmp(back.at(2).text, store.at(2).text) == 0);
    assert(back.find(501, true)->status == MSG_RELAYED);
    { // history saved by the first MeshDog builds (format 1, no generation) still loads
        static uint8_t v1[200000];
        memcpy(v1, buf, 9);
        v1[4] = 1;
        memcpy(v1 + 9, buf + 13, n - 13);
        ChatStore older;
        assert(older.deserialize(v1, n - 4) && older.count() == store.count());
    }
    assert(!back.deserialize(buf, n / 2)); // a cut-off file is refused
    buf[0] ^= 0xFF;
    assert(!back.deserialize(buf, n)); // and a foreign one
    // the store keeps the newest 300
    for (int i = 0; i < 400; i++)
        store.add(incoming(10000 + i, 0x2000, false, 0, "spam", 1764800000));
    assert(store.count() == ChatStore::CAP && store.at(0).id == 10100);
    assert(ChatStore::CAP * sizeof(ChatMsg) < 80000);

    // The journal: a saved history plus the appended changes loads back as exactly what was in memory,
    // through adds that push old messages out, receipts and read marks, with full rewrites now and then.
    {
        static uint8_t base[200000], log[200000], want[200000], got[200000];
        store.nextGeneration();
        size_t baseLen = store.serialize(base, sizeof(base)), logLen = 0;
        store.markSaved();
        srand(7);
        for (int round = 0; round < 300; round++) {
            const int changes = rand() % 6;
            for (int k = 0; k < changes; k++) {
                const int r = rand() % 3;
                if (r == 0)
                    store.add(incoming(30000 + round * 10 + k, 0x4000 + rand() % 5, rand() % 2, rand() % 3, "journal message",
                                       1764900000 + round));
                else if (r == 1 && store.count()) {
                    ChatMsg &m = store.at(rand() % store.count());
                    m.status = MSG_DELIVERED;
                    store.touch(m);
                } else
                    store.markRead(ChatStore::conversationOf(store.at(rand() % store.count())));
            }
            if (rand() % 10 == 0) { // the journal grew too big: write everything
                store.nextGeneration();
                baseLen = store.serialize(base, sizeof(base));
                logLen = 0;
            } else {
                if (logLen == 0) {
                    store.journalHeader(log);
                    logLen = ChatStore::JOURNAL_HEADER;
                }
                logLen += store.journal(log + logLen, sizeof(log) - logLen);
            }
            store.markSaved();
            ChatStore loaded;
            assert(loaded.deserialize(base, baseLen));
            assert(logLen == 0 || loaded.replay(log, logLen) == logLen);
            const size_t a = store.serialize(want, sizeof(want)), b = loaded.serialize(got, sizeof(got));
            assert(a == b && memcmp(want, got, a) == 0);
            assert(loaded.unsavedSize() == 0);
        }
        // Power lost in the middle of an append: everything before the cut-off record still loads
        ChatMsg extra = incoming(39999, 0x4001, false, 0, "the last one", 1764999999);
        store.add(extra);
        const size_t before = logLen;
        logLen += store.journal(log + logLen, sizeof(log) - logLen);
        assert(logLen - before == store.unsavedSize());
        ChatStore cut;
        assert(cut.deserialize(base, baseLen));
        assert(cut.replay(log, logLen - 5) == before); // the backend then writes everything at the next save
        assert(!cut.find(39999, false));
        store.markSaved();
        // A full save finished but the old journal stayed (power lost before it was removed): it is ignored
        static uint8_t old[200000];
        memcpy(old, log, logLen);
        const size_t oldLen = logLen;
        store.nextGeneration();
        baseLen = store.serialize(base, sizeof(base));
        ChatStore fresh;
        assert(fresh.deserialize(base, baseLen));
        assert(fresh.replay(old, oldLen) == 0); // the backend then writes everything at the next save
        const size_t a = store.serialize(want, sizeof(want)), b = fresh.serialize(got, sizeof(got));
        assert(a == b && memcmp(want, got, a) == 0);
    }

    // Large text: the same screens in the bigger font, with fewer, taller rows
    {
        largeText = true;
        App big;
        big.chats = &chats;
        strcpy(big.model.name, "Base Camp");
        big.input(Key::Press);
        big.input(Key::Char, 'm');
        shot(big, "large_list", 30000);
        big.input(Key::Prev);
        big.input(Key::Press);
        shot(big, "large_picker", 30100);
        big.input(Key::Back);
        big.input(Key::Next);
        big.input(Key::Next);
        big.input(Key::Press);
        assert(chats.inChat());
        shot(big, "large_chat", 30200);
        big.input(Key::Back);
        largeText = false;
    }

    // random use never breaks anything
    srand(3);
    for (int i = 0; i < 20000; i++) {
        const int r = rand() % 100;
        const Key k = r < 25 ? Key::Next : r < 45 ? Key::Prev : r < 55 ? Key::Press : r < 62 ? Key::Back : Key::Char;
        if (a.screen() != Screen::Messages)
            a.input(Key::Char, 'm');
        else
            a.input(k, "abc xyz!"[rand() % 8]);
        if (i % 50 == 0)
            store.add(
                incoming(20000 + i, 0x3000 + rand() % 60, rand() % 2, rand() % 2, "random message for the fuzz", 1764800000));
        if (i % 11 == 0) {
            a.tick(20000 + i * 13);
            a.drawFrame(c);
        }
    }
    printf("chat store: %zu bytes, file at most %zu bytes\n", sizeof(ChatMsg) * ChatStore::CAP, store.serializedMax());
    puts("chat checks passed");
}
