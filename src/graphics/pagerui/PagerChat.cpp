#if defined(PAGER_UI)
#include "PagerChat.h"
#include "PagerUiDraw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr int ROWS = 7, ROW_H = 20, LIST_Y = 46;
constexpr int COMPOSE_Y = 186, BUBBLE_W = 330, LINE_H = 16;
constexpr uint32_t MAGIC = 0x4D444348; // "MDCH"
constexpr uint8_t VERSION = 2; // 1 had no generation
constexpr size_t HEADER = 4 * 4 + 5; // a message's fixed fields

// Splits s into lines that fit width w. Returns the number of lines, each as offset and length.
int wrap(lgfx::LGFXBase &g, const char *s, int w, int16_t *start, uint8_t *len, int max)
{
    g.setFont(&fonts::Font2);
    const int n = (int)strlen(s);
    int lines = 0, pos = 0;
    char buf[256];
    while (pos < n && lines < max) {
        int l = 0, lastSpace = -1;
        while (pos + l < n && l < 255) {
            buf[l] = s[pos + l];
            buf[l + 1] = 0;
            if (g.textWidth(buf) > w)
                break;
            if (buf[l] == ' ')
                lastSpace = l;
            l++;
        }
        if (pos + l < n && lastSpace > 0)
            l = lastSpace + 1;
        if (l == 0)
            l = 1;
        start[lines] = (int16_t)pos;
        len[lines] = (uint8_t)l;
        lines++;
        pos += l;
    }
    return lines;
}

const char *statusText(const ChatMsg &m)
{
    switch (m.status) {
    case MSG_SENDING:
        return "sending";
    case MSG_RELAYED:
        return m.flags & MSG_DM ? "on its way" : "sent";
    case MSG_DELIVERED:
        return "delivered";
    default:
        return "";
    }
}
} // namespace

// ---- store ---------------------------------------------------------------------------

ChatStore::ChatStore() : _m(new ChatMsg[CAP]()) {}
ChatStore::~ChatStore()
{
    delete[] _m;
}

void ChatStore::add(const ChatMsg &m)
{
    ChatMsg *slot;
    if (_count < CAP) {
        slot = &_m[(_head + _count) % CAP];
        _count++;
    } else {
        slot = &_m[_head];
        _head = (_head + 1) % CAP;
    }
    *slot = m;
    slot->flags |= MSG_UNSAVED;
    _version++;
}

ChatMsg *ChatStore::find(uint32_t id, bool mine)
{
    for (int i = _count - 1; i >= 0; i--) {
        ChatMsg &m = at(i);
        if (m.id == id && !!(m.flags & MSG_MINE) == mine)
            return &m;
    }
    return nullptr;
}

bool ChatStore::belongs(const ChatMsg &m, const Conversation &c)
{
    return c.dm ? (m.flags & MSG_DM) && m.peer == c.peer : !(m.flags & MSG_DM) && m.channel == c.channel;
}

Conversation ChatStore::conversationOf(const ChatMsg &m)
{
    Conversation c{};
    c.dm = m.flags & MSG_DM;
    c.peer = c.dm ? m.peer : 0;
    c.channel = c.dm ? 0 : m.channel;
    return c;
}

int ChatStore::unread(const Conversation &c) const
{
    int n = 0;
    for (int i = 0; i < _count; i++) {
        const ChatMsg &m = at(i);
        if (!(m.flags & (MSG_READ | MSG_MINE)) && belongs(m, c))
            n++;
    }
    return n;
}

int ChatStore::unreadTotal() const
{
    int n = 0;
    for (int i = 0; i < _count; i++)
        if (!(at(i).flags & (MSG_READ | MSG_MINE)))
            n++;
    return n;
}

void ChatStore::markRead(const Conversation &c)
{
    bool any = false;
    for (int i = 0; i < _count; i++) {
        ChatMsg &m = at(i);
        if (!(m.flags & MSG_READ) && belongs(m, c)) {
            m.flags |= MSG_READ | MSG_UNSAVED;
            any = true;
        }
    }
    if (any)
        _version++;
}

size_t ChatStore::serializedMax() const
{
    return 13 + (size_t)CAP * (HEADER + sizeof(ChatMsg::text));
}

namespace
{
size_t recordSize(const ChatMsg &m)
{
    return HEADER + (m.len < sizeof(m.text) ? m.len : sizeof(m.text) - 1);
}

void putRecord(uint8_t *buf, const ChatMsg &m)
{
    const size_t len = recordSize(m) - HEADER;
    memcpy(buf, &m.id, 4);
    memcpy(buf + 4, &m.from, 4);
    memcpy(buf + 8, &m.peer, 4);
    memcpy(buf + 12, &m.time, 4);
    buf[16] = m.channel;
    buf[17] = m.status;
    buf[18] = m.reason;
    buf[19] = m.flags & ~MSG_UNSAVED;
    buf[20] = (uint8_t)len;
    memcpy(buf + HEADER, m.text, len);
}

// Reads one record; 0 if it is cut off or damaged.
size_t getRecord(const uint8_t *buf, size_t n, ChatMsg &m)
{
    if (n < HEADER)
        return 0;
    m = ChatMsg{};
    memcpy(&m.id, buf, 4);
    memcpy(&m.from, buf + 4, 4);
    memcpy(&m.peer, buf + 8, 4);
    memcpy(&m.time, buf + 12, 4);
    m.channel = buf[16];
    m.status = buf[17];
    m.reason = buf[18];
    m.flags = buf[19] & ~MSG_UNSAVED;
    m.len = buf[20];
    if (m.len >= sizeof(m.text) || HEADER + m.len > n)
        return 0;
    memcpy(m.text, buf + HEADER, m.len);
    m.text[m.len] = 0;
    return HEADER + m.len;
}

constexpr uint8_t RECORD_MARK = 0xA5;  // starts each journal record
constexpr uint8_t JOURNAL_MARK = 0x5A; // starts the journal file, followed by the generation
} // namespace

size_t ChatStore::serialize(uint8_t *buf, size_t n) const
{
    if (n < 13)
        return 0;
    size_t o = 0;
    memcpy(buf + o, &MAGIC, 4);
    o += 4;
    buf[o++] = VERSION;
    const uint32_t c = (uint32_t)_count;
    memcpy(buf + o, &c, 4);
    o += 4;
    memcpy(buf + o, &_gen, 4);
    o += 4;
    for (int i = 0; i < _count; i++) {
        const ChatMsg &m = at(i);
        if (o + recordSize(m) > n)
            return 0;
        putRecord(buf + o, m);
        o += recordSize(m);
    }
    return o;
}

bool ChatStore::deserialize(const uint8_t *buf, size_t n)
{
    uint32_t magic, c;
    if (n < 9)
        return false;
    memcpy(&magic, buf, 4);
    memcpy(&c, buf + 5, 4);
    if (magic != MAGIC || (buf[4] != 1 && buf[4] != VERSION) || c > (uint32_t)CAP)
        return false;
    size_t o = 9;
    _gen = 0;
    if (buf[4] >= 2) {
        if (n < 13)
            return false;
        memcpy(&_gen, buf + 9, 4);
        o = 13;
    }
    _head = _count = 0;
    for (uint32_t i = 0; i < c; i++) {
        ChatMsg m;
        const size_t used = getRecord(buf + o, n - o, m);
        if (!used)
            return false;
        if (m.status == MSG_SENDING) // the acknowledgement can no longer arrive
            m.status = MSG_RELAYED;
        o += used;
        add(m);
    }
    markSaved();
    return true;
}

ChatMsg *ChatStore::same(const ChatMsg &m)
{
    for (int i = _count - 1; i >= 0; i--) {
        ChatMsg &s = at(i);
        if (s.id == m.id && s.from == m.from && s.time == m.time && ((s.flags ^ m.flags) & MSG_MINE) == 0)
            return &s;
    }
    return nullptr;
}

void ChatStore::journalHeader(uint8_t *buf) const
{
    buf[0] = JOURNAL_MARK;
    memcpy(buf + 1, &_gen, 4);
}

size_t ChatStore::unsavedSize() const
{
    size_t n = 0;
    for (int i = 0; i < _count; i++)
        if (at(i).flags & MSG_UNSAVED)
            n += 1 + recordSize(at(i));
    return n;
}

size_t ChatStore::journal(uint8_t *buf, size_t n) const
{
    size_t o = 0;
    for (int i = 0; i < _count; i++) {
        const ChatMsg &m = at(i);
        if (!(m.flags & MSG_UNSAVED))
            continue;
        if (o + 1 + recordSize(m) > n)
            return 0;
        buf[o++] = RECORD_MARK;
        putRecord(buf + o, m);
        o += recordSize(m);
    }
    return o;
}

size_t ChatStore::replay(const uint8_t *buf, size_t n)
{
    uint32_t gen;
    if (n < JOURNAL_HEADER || buf[0] != JOURNAL_MARK)
        return 0;
    memcpy(&gen, buf + 1, 4);
    if (gen != _gen)
        return 0; // written before the history was last saved whole
    size_t o = JOURNAL_HEADER;
    while (o < n && buf[o] == RECORD_MARK) {
        ChatMsg m;
        const size_t used = getRecord(buf + o + 1, n - o - 1, m);
        if (!used)
            break;
        o += 1 + used;
        if (m.status == MSG_SENDING)
            m.status = MSG_RELAYED;
        ChatMsg *s = same(m);
        if (s)
            *s = m;
        else
            add(m);
        _version++;
    }
    markSaved();
    return o;
}

void ChatStore::markSaved()
{
    for (int i = 0; i < _count; i++)
        at(i).flags &= ~MSG_UNSAVED;
}

// ---- screens -------------------------------------------------------------------------

bool Chats::animating(uint32_t now) const
{
    return _inChat || _notice.active(now); // the cursor blinks in a chat
}

void Chats::open()
{
    _inChat = false;
    _index = _top = 0;
    listConversations();
}

void Chats::openConversation(const Conversation &c)
{
    _inChat = true;
    _cur = c;
    _scroll = 0;
    _store.markRead(c);
}

void Chats::title(const Conversation &c, char *buf, size_t n)
{
    if (c.dm) {
        char sn[8], ln[40];
        if (_backend.nodeName(c.peer, sn, sizeof(sn), ln, sizeof(ln)) && ln[0])
            snprintf(buf, n, "%s", ln);
        else
            snprintf(buf, n, "!%08x", (unsigned)c.peer);
    } else {
        char name[16];
        if (!_backend.channelName(c.channel, name, sizeof(name)))
            snprintf(name, sizeof(name), "channel %d", c.channel + 1);
        snprintf(buf, n, "#%s", name);
    }
}

// Every enabled channel, then each node with messages; the most recent first.
void Chats::listConversations()
{
    _convCount = 0;
    char name[16];
    for (int ch = 0; ch < 8 && _convCount < MAX_CONV; ch++)
        if (_backend.channelName(ch, name, sizeof(name))) {
            _conv[_convCount] = Conversation{false, 0, (uint8_t)ch};
            _convLast[_convCount] = 0;
            _convCount++;
        }
    for (int i = 0; i < _store.count(); i++) {
        const ChatMsg &m = _store.at(i);
        const Conversation c = ChatStore::conversationOf(m);
        int k = 0;
        while (k < _convCount && !(_conv[k] == c))
            k++;
        if (k == _convCount) {
            if (_convCount >= MAX_CONV || (!c.dm && !_backend.channelName(c.channel, name, sizeof(name))))
                continue; // no room, or a channel since disabled
            _conv[_convCount++] = c;
        }
        _convLast[k] = (uint32_t)(i + 1); // position in the store stands in for time, which may be unknown
    }
    for (int i = 1; i < _convCount; i++) {
        const Conversation c = _conv[i];
        const uint32_t l = _convLast[i];
        int j = i - 1;
        while (j >= 0 && _convLast[j] < l) {
            _conv[j + 1] = _conv[j];
            _convLast[j + 1] = _convLast[j];
            j--;
        }
        _conv[j + 1] = c;
        _convLast[j + 1] = l;
    }
    if (_index >= _convCount)
        _index = _convCount ? _convCount - 1 : 0;
}

void Chats::sendDraft(uint32_t now)
{
    if (!_draft[0])
        return;
    char why[64] = "";
    const uint32_t id = _backend.send(_cur, _draft, why, sizeof(why));
    if (!id) {
        _notice.say(why[0] ? why : "could not send", now);
        return;
    }
    ChatMsg m{};
    m.id = id;
    m.from = _backend.ourNum();
    m.peer = _cur.dm ? _cur.peer : 0;
    m.channel = _cur.channel;
    m.time = _backend.now();
    m.status = MSG_SENDING;
    m.flags = MSG_MINE | MSG_READ | (_cur.dm ? MSG_DM : 0);
    m.len = (uint8_t)strlen(_draft);
    memcpy(m.text, _draft, m.len + 1);
    _store.add(m);
    _backend.stored(id);
    _draft[0] = 0;
    _scroll = 0;
}

bool Chats::input(Key k, char c, uint32_t now)
{
    if (_inChat) {
        if (k == Key::Char) {
            const size_t len = strlen(_draft);
            if (len < TEXT_MAX)
                _draft[len] = c, _draft[len + 1] = 0;
            else
                _notice.say("200 bytes at most", now);
        } else if (k == Key::Press) {
            sendDraft(now);
        } else if (k == Key::DeleteWord) {
            deleteWord(_draft);
        } else if (k == Key::Back && _draft[0]) {
            size_t n = strlen(_draft);
            while (n > 0 && ((unsigned char)_draft[n - 1] & 0xC0) == 0x80)
                _draft[--n] = 0;
            if (n)
                _draft[n - 1] = 0;
        } else if (k == Key::Prev) {
            _scroll++; // older; clamped when drawn
        } else if (k == Key::Next && _scroll > 0) {
            _scroll--;
        } else if (k == Key::Back || k == Key::Cancel) {
            _inChat = false;
            listConversations();
        }
        return true;
    }
    if (k == Key::Next && _index + 1 < _convCount)
        _index++;
    else if (k == Key::Prev && _index > 0)
        _index--;
    else if ((k == Key::Press) && _convCount)
        openConversation(_conv[_index]);
    else if (k == Key::Back || k == Key::Cancel)
        return false;
    keepVisible(_top, _index, ROWS);
    return true;
}

void Chats::drawList(lgfx::LGFXBase &g, uint32_t now)
{
    listConversations();
    text(g, "MESSAGES", 8, 22, ACCENT);
    const int total = _store.unreadTotal();
    if (total) {
        char b[24];
        snprintf(b, sizeof(b), "%d unread", total);
        text(g, b, WIDTH - 8, 22, AMBER, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    for (int r = 0; r < ROWS && _top + r < _convCount; r++) {
        const int i = _top + r;
        const Conversation &c = _conv[i];
        const int y = LIST_Y + r * ROW_H;
        const bool sel = i == _index;
        if (sel)
            rowHighlight(g, y, ROW_H);
        char t[44];
        title(c, t, sizeof(t));
        char tc[44];
        ascii(t, tc, sizeof(tc));
        fit(g, tc, 150);
        const int unread = _store.unread(c);
        text(g, tc, 10, y + 1, unread ? TEXT : (sel ? TEXT : DIM));
        // the newest message, after the name
        const ChatMsg *last = nullptr;
        for (int k = _store.count() - 1; k >= 0 && !last; k--)
            if (ChatStore::belongs(_store.at(k), c))
                last = &_store.at(k);
        int right = WIDTH - 12;
        if (unread) {
            char b[8];
            snprintf(b, sizeof(b), "%d", unread);
            g.setFont(&fonts::Font2);
            const int w = g.textWidth(b) + 12;
            g.fillRoundRect(right - w, y + 1, w, 16, 7, rgb(g, AMBER));
            text(g, b, right - w / 2, y + 1, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
            right -= w + 8;
        }
        if (last) {
            char when[16] = "";
            if (last->time)
                _backend.clock(last->time, when, sizeof(when));
            text(g, when, right, y + 1, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
            g.setFont(&fonts::Font2);
            right -= g.textWidth(when) + 10;
            char prev[80];
            snprintf(prev, sizeof(prev), "%s%.70s", last->flags & MSG_MINE ? "you: " : "", last->text);
            char pc[80];
            ascii(prev, pc, sizeof(pc));
            fit(g, pc, right - 170);
            text(g, pc, 170, y + 1, DIM);
        } else {
            text(g, "no messages yet", 170, y + 1, LINE);
        }
    }
    if (!_convCount)
        text(g, "no channels enabled", WIDTH / 2, 100, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    text(g, "press: open   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
}

void Chats::drawChat(lgfx::LGFXBase &g, uint32_t now)
{
    char t[44];
    title(_cur, t, sizeof(t));
    text(g, t, 8, 22, ACCENT);
    if (_cur.dm)
        text(g, "direct message", WIDTH - 8, 22, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    _store.markRead(_cur); // anything arriving while it is open has been seen

    // Messages, newest at the bottom; _scroll hides the newest ones to read back
    int idx[ChatStore::CAP];
    int n = 0;
    for (int i = 0; i < _store.count(); i++)
        if (ChatStore::belongs(_store.at(i), _cur))
            idx[n++] = i;
    if (_scroll > (n ? n - 1 : 0))
        _scroll = n ? n - 1 : 0;
    int y = COMPOSE_Y - 4;
    g.setClipRect(0, 44, WIDTH, COMPOSE_Y - 46);
    for (int k = n - 1 - _scroll; k >= 0 && y > 44; k--) {
        const ChatMsg &m = _store.at(idx[k]);
        const bool mine = m.flags & MSG_MINE;
        char clean[256];
        ascii(m.text, clean, sizeof(clean));
        int16_t starts[16];
        uint8_t lens[16];
        const int lines = wrap(g, clean, BUBBLE_W - 16, starts, lens, 16);
        int widest = 0;
        char line[256];
        for (int l = 0; l < lines; l++) {
            memcpy(line, clean + starts[l], lens[l]);
            line[lens[l]] = 0;
            const int w = g.textWidth(line);
            widest = w > widest ? w : widest;
        }
        // the line above the bubble: who and when, and for ours how it went
        char meta[80] = "", when[16] = "";
        if (m.time)
            _backend.clock(m.time, when, sizeof(when));
        if (mine) {
            if (m.status == MSG_FAILED)
                snprintf(meta, sizeof(meta), "%s  failed: %s", when, _backend.failure(m.reason));
            else
                snprintf(meta, sizeof(meta), "%s  %s", when, statusText(m));
        } else {
            char sn[8] = "", ln[40] = "";
            _backend.nodeName(m.from, sn, sizeof(sn), ln, sizeof(ln));
            snprintf(meta, sizeof(meta), "%s  %s", ln[0] ? ln : sn[0] ? sn : "?", when);
        }
        const int bh = lines * LINE_H + 6, bw = widest + 16;
        y -= bh;
        const int bx = mine ? WIDTH - 10 - bw : 10;
        g.fillRoundRect(bx, y, bw, bh, 6, rgb(g, mine ? ACCENT_DIM : PANEL));
        if (!mine)
            g.drawRoundRect(bx, y, bw, bh, 6, rgb(g, LINE));
        for (int l = 0; l < lines; l++) {
            memcpy(line, clean + starts[l], lens[l]);
            line[lens[l]] = 0;
            text(g, line, bx + 8, y + 3 + l * LINE_H, mine ? 0xe8fff4 : TEXT);
        }
        y -= 16;
        const uint32_t metaColor = mine && m.status == MSG_FAILED ? RED : mine && m.status == MSG_DELIVERED ? ACCENT : DIM;
        text(g, meta, mine ? WIDTH - 12 : 12, y, metaColor, &fonts::Font2,
             mine ? lgfx::textdatum_t::top_right : lgfx::textdatum_t::top_left);
        y -= 4;
    }
    g.clearClipRect();
    if (!n)
        text(g, "no messages yet: type below to start", WIDTH / 2, 100, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
    if (_scroll)
        text(g, "newer below - turn the wheel", WIDTH / 2, COMPOSE_Y - 18, AMBER, &fonts::Font2, lgfx::textdatum_t::top_center);

    // compose line
    g.fillRect(0, COMPOSE_Y, WIDTH, HEIGHT - COMPOSE_Y, rgb(g, PANEL));
    g.drawFastHLine(0, COMPOSE_Y, WIDTH, rgb(g, LINE));
    char counter[12];
    snprintf(counter, sizeof(counter), "%u/%d", (unsigned)strlen(_draft), TEXT_MAX);
    if (_draft[0]) {
        char shown[TEXT_MAX + 1];
        ascii(_draft, shown, sizeof(shown));
        g.setFont(&fonts::Font2);
        const char *tail = shown;
        while (*tail && g.textWidth(tail) > WIDTH - 90)
            tail++;
        text(g, tail, 10, COMPOSE_Y + 9, TEXT);
        if ((now / 500) & 1)
            g.fillRect(11 + g.textWidth(tail), COMPOSE_Y + 9, 7, 15, rgb(g, ACCENT));
        text(g, counter, WIDTH - 10, COMPOSE_Y + 9, strlen(_draft) > TEXT_MAX - 20 ? AMBER : DIM, &fonts::Font2,
             lgfx::textdatum_t::top_right);
    } else {
        text(g, "type a message   enter: send   wheel: scroll   backspace: back", WIDTH / 2, COMPOSE_Y + 9, DIM, &fonts::Font2,
             lgfx::textdatum_t::top_center);
    }
}

void Chats::draw(lgfx::LGFXBase &g, uint32_t now)
{
    if (_inChat)
        drawChat(g, now);
    else
        drawList(g, now);
    _notice.draw(g, now, 160);
}

} // namespace pagerui
#endif
