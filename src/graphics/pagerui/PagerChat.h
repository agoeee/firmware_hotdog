// Chats: channel and direct-message conversations, with delivery status and saved history.
// Builds on a PC as well as the device (no Arduino or firmware calls).
#pragma once
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{

constexpr int TEXT_MAX = 200; // bytes per message, as the phone apps allow

enum MsgStatus : uint8_t {
    MSG_RECEIVED,
    MSG_SENDING,   // waiting for an acknowledgement
    MSG_RELAYED,   // another node passed it on (a broadcast heard, or a DM on its way)
    MSG_DELIVERED, // the recipient acknowledged it
    MSG_FAILED,    // reason holds the routing error
};
enum MsgFlags : uint8_t {
    MSG_MINE = 1,
    MSG_READ = 2,
    MSG_DM = 4,
    MSG_UNSAVED = 0x80, // changed since the last save; kept in memory only
};

struct ChatMsg {
    uint32_t id;   // packet id
    uint32_t from; // sender
    uint32_t peer; // a DM's other node; 0 for a channel
    uint32_t time; // seconds since 1970, 0 if the clock was unknown
    uint8_t channel;
    uint8_t status;
    uint8_t reason;
    uint8_t flags;
    uint8_t len;
    char text[TEXT_MAX + 34]; // received messages can be a little longer than ours
};

struct Conversation {
    bool dm;
    uint32_t peer;   // node, for a DM
    uint8_t channel; // channel index, for a channel
    bool operator==(const Conversation &o) const { return dm == o.dm && (dm ? peer == o.peer : channel == o.channel); }
};

// The newest messages, oldest dropped first. Lives in PSRAM on the device.
class ChatStore
{
  public:
    static constexpr int CAP = 300;
    ChatStore();
    ~ChatStore();

    void add(const ChatMsg &m);
    ChatMsg *find(uint32_t id, bool mine);
    int count() const { return _count; }
    const ChatMsg &at(int i) const { return _m[(_head + i) % CAP]; } // 0 is the oldest
    ChatMsg &at(int i) { return _m[(_head + i) % CAP]; }
    static bool belongs(const ChatMsg &m, const Conversation &c);
    static Conversation conversationOf(const ChatMsg &m);
    int unreadTotal() const;
    void markRead(const Conversation &c);
    void touch(ChatMsg &m) // after changing m in place
    {
        m.flags |= MSG_UNSAVED;
        _version++;
    }
    uint32_t version() const { return _version; } // changes whenever the contents do

    // Saved form: a small header, then each message without its unused text bytes.
    size_t serializedMax() const;
    size_t serialize(uint8_t *buf, size_t n) const;
    bool deserialize(const uint8_t *buf, size_t n);

    // Journal: the messages added or changed since the last save, as records to append to a log, so a
    // save costs a few hundred bytes instead of the whole history. Replaying the log over the saved
    // history gives the store back. A cut-off last record (power lost mid-write) is ignored.
    // Each full save starts a new generation; a journal from an older one (a full save finished but the old
    // journal could not be removed) is ignored rather than replayed over newer history.
    void nextGeneration() { _gen++; }
    static constexpr size_t JOURNAL_HEADER = 5;
    void journalHeader(uint8_t *buf) const; // starts every journal file
    size_t unsavedSize() const;             // bytes journal() would write
    size_t journal(uint8_t *buf, size_t n) const;
    size_t replay(const uint8_t *buf, size_t n); // a whole journal file; returns the bytes it could use
    void markSaved();                            // after journal() or serialize() reached flash

  private:
    ChatMsg *same(const ChatMsg &m); // the stored copy of m, matched on what never changes
    ChatMsg *_m;
    int _head = 0, _count = 0;
    uint32_t _version = 1;
    uint32_t _gen = 0;
    mutable uint32_t _unreadAt = 0; // version _unread was counted at
    mutable int _unread = 0;
};

// Someone to start a direct message with.
struct Contact {
    uint32_t num;
    char shortName[5];
    char longName[25];
    bool favorite;
    uint32_t lastHeard; // seconds since 1970, 0 if never
};

class ChatBackend
{
  public:
    virtual ~ChatBackend() = default;
    virtual uint32_t ourNum() = 0;
    virtual uint32_t now() = 0;                                   // seconds since 1970, 0 if unknown
    virtual void clock(uint32_t t, char *buf, size_t n) = 0;      // "9:41" or "Tue 9:41" in the user's settings
    virtual bool channelName(int index, char *buf, size_t n) = 0; // false for a disabled channel
    virtual bool nodeName(uint32_t num, char *shortName, size_t sn, char *longName, size_t ln) = 0;
    // Sends text and returns the packet id, or 0 with why set.
    virtual uint32_t send(const Conversation &c, const char *text, char *why, size_t n) = 0;
    // The message with this id is now in the store: apply any receipt that arrived while sending.
    virtual void stored(uint32_t id) {}
    virtual const char *failure(uint8_t reason) = 0; // a routing error in a few words
    // "Today", "Yesterday" or "Thu, Dec 3" for a message's day, in the user's time zone
    virtual void day(uint32_t t, char *buf, size_t n) = 0;
    // Nodes one can message: favourites first, then the most recently heard. Returns how many.
    virtual int contacts(Contact *out, int max) = 0;
};

class Chats
{
  public:
    Chats(ChatStore &store, ChatBackend &backend) : _store(store), _backend(backend) {}

    void open();
    void openConversation(const Conversation &c);
    bool input(Key k, char c, uint32_t now); // false: leave the messages screen
    void draw(lgfx::LGFXBase &g, uint32_t now);
    bool animating(uint32_t now) const;
    int depth() const { return _inChat ? 1 : 0; }

    // For tests
    int conversations() const { return _convCount; }
    const char *draft() const { return _draft; }
    const char *notice() const { return _notice.text; }
    bool inChat() const { return _inChat; }
    bool picking() const { return _picking; }
    int selected() const { return _index; }
    int contactsShown() const { return _shownCount; }

  private:
    void listConversations();
    void title(const Conversation &c, char *buf, size_t n);
    void drawList(lgfx::LGFXBase &g);
    void drawChat(lgfx::LGFXBase &g, uint32_t now);
    void sendDraft(uint32_t now);
    void drawPicker(lgfx::LGFXBase &g);
    bool pickerInput(Key k, char c);
    void filterContacts();

    ChatStore &_store;
    ChatBackend &_backend;

    static constexpr int MAX_CONV = 48;
    Conversation _conv[MAX_CONV];
    uint32_t _convLast[MAX_CONV];
    uint16_t _convUnread[MAX_CONV];
    int _unreadTotal = 0;
    int _convCount = 0;
    int _index = 0, _top = 0; // row 0 is "new message", conversations follow

    // New message: pick a contact
    static constexpr int MAX_CONTACTS = 256; // the node database holds up to 250
    bool _picking = false;
    Contact _contacts[MAX_CONTACTS];
    int _contactCount = 0;
    int16_t _shown[MAX_CONTACTS];
    int _shownCount = 0, _pIndex = 0, _pTop = 0;
    char _filter[16] = "";

    bool _inChat = false;
    Conversation _cur{};
    int _scroll = 0; // messages hidden below the bottom, for reading back
    char _draft[TEXT_MAX + 1] = "";
    Conversation _draftFor{};         // who _draft was typed to
    int16_t _visible[ChatStore::CAP]; // the open conversation's messages, rebuilt each frame

    Notice _notice;
};

} // namespace pagerui
