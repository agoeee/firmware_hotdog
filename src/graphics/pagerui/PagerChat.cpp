#if defined(PAGER_UI)
#include "PagerChat.h"
#include "PagerNodes.h"
#include "PagerUiDraw.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pagerui
{
namespace
{
constexpr int LIST_Y = 46;
constexpr int COMPOSE_Y = 186, BUBBLE_W = 330;
constexpr int CHIP_W = 34; // short-name badge
int lineH() { return largeText ? 24 : 16; }    // message text lines
int pickRows() { return largeText ? 5 : 6; }   // contact picker rows
int pickH() { return largeText ? 28 : 22; }
constexpr uint32_t MAGIC = 0x4D444348; // "MDCH"
constexpr uint8_t VERSION = 2; // 1 had no generation
constexpr size_t HEADER = 4 * 4 + 5; // a message's fixed fields

// Splits s into lines that fit width w. Returns the number of lines, each as offset and length.
int wrap(lgfx::LGFXBase &g, const char *s, int w, int16_t *start, uint8_t *len, int max)
{
    g.setFont(body());
    const int n = (int)strlen(s);
    int lines = 0, pos = 0;
    while (pos < n && lines < max) {
        // Widths add up character by character (these fonts have no kerning), so each character is
        // measured once instead of re-measuring the whole line as it grows
        int l = 0, lastSpace = -1, width = 0;
        while (pos + l < n && l < 255) {
            const char ch[2] = {s[pos + l], 0};
            width += g.textWidth(ch);
            if (width > w)
                break;
            if (s[pos + l] == ' ')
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

int ChatStore::unreadTotal() const
{
    if (_unreadAt == _version) // counted already since the last change
        return _unread;
    int n = 0;
    for (int i = 0; i < _count; i++)
        if (!(at(i).flags & (MSG_READ | MSG_MINE)))
            n++;
    _unread = n;
    _unreadAt = _version;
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
    _inChat = _picking = false;
    _top = 0;
    listConversations();
    _index = _convCount ? 1 : 0; // the most recent conversation; "new message" sits above it
}

void Chats::openConversation(const Conversation &c)
{
    _inChat = true;
    _picking = false;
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

// Every enabled channel, then each node with messages; the most recent first. One pass over the
// history (it lives in PSRAM, so each pass costs) also counts unread messages per conversation.
void Chats::listConversations()
{
    _convCount = 0;
    _unreadTotal = 0;
    char name[16];
    for (int ch = 0; ch < 8 && _convCount < MAX_CONV; ch++)
        if (_backend.channelName(ch, name, sizeof(name))) {
            _conv[_convCount] = Conversation{false, 0, (uint8_t)ch};
            _convLast[_convCount] = 0;
            _convUnread[_convCount] = 0;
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
            _convUnread[_convCount] = 0;
            _conv[_convCount++] = c;
        }
        _convLast[k] = (uint32_t)(i + 1); // position in the store stands in for time, which may be unknown
        if (!(m.flags & (MSG_READ | MSG_MINE))) {
            _convUnread[k]++;
            _unreadTotal++;
        }
    }
    for (int i = 1; i < _convCount; i++) {
        const Conversation c = _conv[i];
        const uint32_t l = _convLast[i];
        const uint16_t u = _convUnread[i];
        int j = i - 1;
        while (j >= 0 && _convLast[j] < l) {
            _conv[j + 1] = _conv[j];
            _convLast[j + 1] = _convLast[j];
            _convUnread[j + 1] = _convUnread[j];
            j--;
        }
        _conv[j + 1] = c;
        _convLast[j + 1] = l;
        _convUnread[j + 1] = u;
    }
    if (_index > _convCount) // row 0 is "new message", so the last conversation is row _convCount
        _index = _convCount;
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
    if (_picking)
        return pickerInput(k, c);
    if (k == Key::Next && _index < _convCount)
        _index++;
    else if (k == Key::Prev && _index > 0)
        _index--;
    else if (k == Key::Press && _index == 0) {
        _picking = true;
        _filter[0] = 0;
        _pIndex = _pTop = 0;
        _contactCount = _backend.contacts(_contacts, MAX_CONTACTS);
        filterContacts();
    } else if (k == Key::Press)
        openConversation(_conv[_index - 1]);
    else if (k == Key::Back || k == Key::Cancel)
        return false;
    keepVisible(_top, _index, rows());
    return true;
}

namespace
{
bool containsNoCase(const char *hay, const char *needle)
{
    if (!*needle)
        return true;
    for (; *hay; hay++) {
        const char *h = hay, *n = needle;
        while (*h && *n && tolower((unsigned char)*h) == tolower((unsigned char)*n))
            h++, n++;
        if (!*n)
            return true;
    }
    return false;
}
} // namespace

void Chats::filterContacts()
{
    _shownCount = 0;
    for (int i = 0; i < _contactCount; i++)
        if (containsNoCase(_contacts[i].longName, _filter) || containsNoCase(_contacts[i].shortName, _filter))
            _shown[_shownCount++] = (int16_t)i;
    if (_pIndex >= _shownCount)
        _pIndex = _shownCount ? _shownCount - 1 : 0;
    keepVisible(_pTop, _pIndex, pickRows(), _shownCount);
}

bool Chats::pickerInput(Key k, char c)
{
    const size_t fl = strlen(_filter);
    if (k == Key::Char && c > ' ' && fl + 1 < sizeof(_filter)) {
        _filter[fl] = c;
        _filter[fl + 1] = 0;
        _pIndex = _pTop = 0;
        filterContacts();
    } else if ((k == Key::Back || k == Key::DeleteWord) && fl) {
        _filter[k == Key::DeleteWord ? 0 : fl - 1] = 0;
        filterContacts();
    } else if (k == Key::Back || k == Key::Cancel) {
        _picking = false;
    } else if (k == Key::Next && _pIndex + 1 < _shownCount) {
        _pIndex++;
    } else if (k == Key::Prev && _pIndex > 0) {
        _pIndex--;
    } else if (k == Key::Press && _shownCount) {
        openConversation(Conversation{true, _contacts[_shown[_pIndex]].num, 0});
    }
    keepVisible(_pTop, _pIndex, pickRows(), _shownCount);
    return true;
}

namespace
{
// A short-name badge in the node's colour, like the node list's
void chip(lgfx::LGFXBase &g, int x, int y, const char *label, uint32_t color)
{
    char l[8];
    ascii(label, l, sizeof(l));
    g.fillRoundRect(x, y, CHIP_W, 16, 5, rgb(g, color));
    text(g, l, x + CHIP_W / 2, y, BG, &fonts::Font2, lgfx::textdatum_t::top_center);
}

// One tick: on its way or sent; two: delivered
void ticks(lgfx::LGFXBase &g, int x, int y, int count, uint32_t color)
{
    for (int i = 0; i < count; i++) {
        const int ox = x + i * 6;
        // two passes a pixel apart for a bold stroke (drawWideLine resets the clip rectangle)
        for (int d = 0; d < 2; d++) {
            g.drawLine(ox + d, y + 4, ox + 3 + d, y + 8, rgb(g, color));
            g.drawLine(ox + 3 + d, y + 8, ox + 9 + d, y, rgb(g, color));
        }
    }
}

uint32_t dayOf(uint32_t t)
{
    return t / 86400; // only notices a change; the label comes from the backend
}
} // namespace

void Chats::drawList(lgfx::LGFXBase &g)
{
    if (_picking) {
        drawPicker(g);
        return;
    }
    listConversations();
    text(g, "MESSAGES", 8, 22, ACCENT);
    const int total = _unreadTotal;
    if (total) {
        char b[24];
        snprintf(b, sizeof(b), "%d unread", total);
        text(g, b, WIDTH - 8, 22, AMBER, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    const int listRows = _convCount + 1;
    for (int r = 0; r < rows() && _top + r < listRows; r++) {
        const int i = _top + r;
        const int y = LIST_Y + r * rowH();
        const bool sel = i == _index;
        if (sel)
            rowHighlight(g, y, rowH());
        if (i == 0) {
            g.drawRoundRect(10, y + 1, CHIP_W, 16, 5, rgb(g, ACCENT));
            text(g, "+", 10 + CHIP_W / 2, y, ACCENT, &fonts::Font2, lgfx::textdatum_t::top_center);
            text(g, "New message", 54, y + 1, sel ? TEXT : ACCENT, body());
            text(g, "pick a contact", WIDTH - 12, y + 1, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
            continue;
        }
        const Conversation &c = _conv[i - 1];
        if (c.dm) {
            char sn[8] = "", ln[8];
            _backend.nodeName(c.peer, sn, sizeof(sn), ln, sizeof(ln));
            chip(g, 10, y + 1, sn[0] ? sn : "?", badgeColor(c.peer));
        } else {
            g.fillRoundRect(10, y + 1, CHIP_W, 16, 5, rgb(g, ACCENT_DIM));
            text(g, "#", 10 + CHIP_W / 2, y, TEXT, &fonts::Font2, lgfx::textdatum_t::top_center);
        }
        char t[44];
        title(c, t, sizeof(t));
        char tc[44];
        ascii(c.dm ? t : t + 1, tc, sizeof(tc)); // the badge already says it is a channel
        fit(g, tc, largeText ? 150 : 120, body());
        const int unread = _convUnread[i - 1];
        text(g, tc, 54, y + 1, unread || sel ? TEXT : DIM, body());
        // the newest message, after the name (listConversations noted where it is)
        const ChatMsg *last = _convLast[i - 1] ? &_store.at((int)_convLast[i - 1] - 1) : nullptr;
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
            const int px = largeText ? 214 : 184;
            fit(g, pc, right - px, body());
            text(g, pc, px, y + 1, unread ? TEXT : DIM, body());
        } else {
            text(g, "no messages yet", largeText ? 214 : 184, y + 1, LINE, body());
        }
    }
    scrollBar(g, LIST_Y, rowH(), rows(), listRows, _top);
    text(g, "press: open   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
}

void Chats::drawPicker(lgfx::LGFXBase &g)
{
    text(g, "NEW MESSAGE", 8, 22, ACCENT);
    char f[40];
    if (_filter[0])
        snprintf(f, sizeof(f), "find: %s", _filter);
    else
        snprintf(f, sizeof(f), "%d contacts", _shownCount);
    text(g, f, WIDTH - 8, 22, _filter[0] ? AMBER : DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    const uint32_t nowS = _backend.now();
    for (int r = 0; r < pickRows() && _pTop + r < _shownCount; r++) {
        const int i = _pTop + r;
        const Contact &ct = _contacts[_shown[i]];
        const int y = LIST_Y + r * pickH();
        const bool sel = i == _pIndex;
        if (sel)
            rowHighlight(g, y, pickH());
        chip(g, 10, y + 2, ct.shortName[0] ? ct.shortName : "?", badgeColor(ct.num));
        char ln[32];
        ascii(ct.longName[0] ? ct.longName : "unnamed node", ln, sizeof(ln));
        fit(g, ln, 260, body());
        text(g, ln, 54, y + 3, sel ? TEXT : DIM, body());
        if (ct.favorite)
            text(g, "favorite", 330, y + 3, AMBER);
        if (ct.lastHeard && nowS > ct.lastHeard) {
            char a[16];
            ago(nowS - ct.lastHeard, a, sizeof(a));
            text(g, a, WIDTH - 12, y + 3, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
        }
    }
    scrollBar(g, LIST_Y, pickH(), pickRows(), _shownCount, _pTop);
    if (!_shownCount)
        text(g, _filter[0] ? "no one matches" : "no nodes heard yet", WIDTH / 2, 100, DIM, &fonts::Font2,
             lgfx::textdatum_t::top_center);
    text(g, "type: find   press: message   backspace: back", WIDTH / 2, 190, ACCENT_DIM, &fonts::Font2,
         lgfx::textdatum_t::top_center);
}

void Chats::drawChat(lgfx::LGFXBase &g, uint32_t now)
{
    char t[44];
    title(_cur, t, sizeof(t));
    if (_cur.dm) {
        char sn[8] = "", ln[8];
        _backend.nodeName(_cur.peer, sn, sizeof(sn), ln, sizeof(ln));
        chip(g, 8, 22, sn[0] ? sn : "?", badgeColor(_cur.peer));
        text(g, t, 50, 22, ACCENT);
        text(g, "direct message", WIDTH - 8, 22, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    } else {
        text(g, t, 8, 22, ACCENT);
        text(g, "channel", WIDTH - 8, 22, DIM, &fonts::Font2, lgfx::textdatum_t::top_right);
    }
    g.drawFastHLine(0, 42, WIDTH, rgb(g, LINE));
    _store.markRead(_cur); // anything arriving while it is open has been seen

    // Messages, newest at the bottom; _scroll hides the newest ones to read back
    int16_t *idx = _visible;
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
        const ChatMsg *prev = k > 0 ? &_store.at(idx[k - 1]) : nullptr;
        const bool mine = m.flags & MSG_MINE;
        // A new group: another sender, ten minutes apart, or another day
        const bool newDay = !prev || (m.time && prev->time && dayOf(m.time) != dayOf(prev->time));
        const bool group = newDay || prev->from != m.from || ((prev->flags ^ m.flags) & MSG_MINE) ||
                           (m.time && prev->time && m.time - prev->time > 600);
        char clean[256];
        ascii(m.text, clean, sizeof(clean));
        int16_t starts[16];
        uint8_t lens[16];
        const int textW = BUBBLE_W - 16 - (mine ? 18 : 0);
        const int lines = wrap(g, clean, textW, starts, lens, 16);
        int widest = 0;
        char line[256];
        for (int l = 0; l < lines; l++) {
            memcpy(line, clean + starts[l], lens[l]);
            line[lens[l]] = 0;
            const int w = g.textWidth(line);
            widest = w > widest ? w : widest;
        }
        const bool failed = mine && m.status == MSG_FAILED;
        if (failed) { // why, under the bubble
            char why[48];
            snprintf(why, sizeof(why), "not sent: %s", _backend.failure(m.reason));
            y -= 15;
            text(g, why, WIDTH - 12, y, RED, &fonts::Font2, lgfx::textdatum_t::top_right);
        }
        const int bh = lines * lineH() + 6, bw = widest + 16 + (mine ? 18 : 0);
        y -= bh;
        const int bx = mine ? WIDTH - 10 - bw : (_cur.dm ? 10 : 10 + CHIP_W + 6);
        if (mine) {
            g.fillRoundRect(bx, y, bw, bh, 7, rgb(g, ACCENT_DIM));
            if (failed)
                g.drawRoundRect(bx, y, bw, bh, 7, rgb(g, RED));
            // how it went, in the corner: dots sending, one tick sent, two delivered
            const int tx = bx + bw - 20, ty = y + bh - 13;
            if (m.status == MSG_SENDING)
                for (int d = 0; d < 3; d++)
                    g.fillRect(tx + d * 4, ty + 5, 2, 2, rgb(g, TEXT));
            else if (m.status == MSG_RELAYED)
                ticks(g, tx + 2, ty, 1, TEXT);
            else if (m.status == MSG_DELIVERED)
                ticks(g, tx - 2, ty, 2, TEXT);
            else if (failed)
                text(g, "!", tx + 4, ty - 4, RED);
        } else {
            g.fillRoundRect(bx, y, bw, bh, 7, rgb(g, PANEL));
            g.drawRoundRect(bx, y, bw, bh, 7, rgb(g, _cur.dm ? LINE : (badgeColor(m.from) >> 1) & 0x7f7f7f));
        }
        for (int l = 0; l < lines; l++) {
            memcpy(line, clean + starts[l], lens[l]);
            line[lens[l]] = 0;
            text(g, line, bx + 8, y + 3 + l * lineH(), TEXT, body());
        }
        if (group) {
            // who and when, over the group's first bubble; on a channel the sender's badge beside it
            char when[16] = "";
            if (m.time)
                _backend.clock(m.time, when, sizeof(when));
            if (!mine && !_cur.dm) {
                char sn[8] = "", ln[40] = "";
                _backend.nodeName(m.from, sn, sizeof(sn), ln, sizeof(ln));
                chip(g, 10, y, sn[0] ? sn : "?", badgeColor(m.from));
                y -= 17;
                char lc[40], meta[64];
                ascii(ln[0] ? ln : sn[0] ? sn : "?", lc, sizeof(lc));
                snprintf(meta, sizeof(meta), "%s  %s", lc, when);
                text(g, meta, 10 + CHIP_W + 8, y + 1, DIM);
            } else {
                y -= 17;
                text(g, when, mine ? WIDTH - 12 : 12, y + 1, DIM, &fonts::Font2,
                     mine ? lgfx::textdatum_t::top_right : lgfx::textdatum_t::top_left);
            }
            if (newDay && m.time) {
                char d[24];
                _backend.day(m.time, d, sizeof(d));
                y -= 19;
                g.setFont(&fonts::Font2);
                const int w = g.textWidth(d) + 16;
                g.drawFastHLine(20, y + 9, WIDTH / 2 - w / 2 - 20, rgb(g, LINE));
                g.drawFastHLine(WIDTH / 2 + w / 2, y + 9, WIDTH / 2 - w / 2 - 20, rgb(g, LINE));
                text(g, d, WIDTH / 2, y + 1, DIM, &fonts::Font2, lgfx::textdatum_t::top_center);
            }
            y -= 4;
        } else {
            y -= 3;
        }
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
        g.setFont(body());
        const char *tail = shown;
        while (*tail && g.textWidth(tail) > WIDTH - 90)
            tail++;
        const int ty = largeText ? COMPOSE_Y + 6 : COMPOSE_Y + 9;
        text(g, tail, 10, ty, TEXT, body());
        g.setFont(body());
        if ((now / 500) & 1)
            g.fillRect(11 + g.textWidth(tail), ty, 7, largeText ? 20 : 15, rgb(g, ACCENT));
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
        drawList(g);
    _notice.draw(g, now, 160);
}

} // namespace pagerui
#endif
