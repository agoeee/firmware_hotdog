// The node list and node details, with the actions the web client offers on a node.
// Builds on a PC as well as the device (no Arduino or firmware calls).
#pragma once
#include "PagerUiCore.h"
#include "PagerUiDraw.h"
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{

// What the screens show about one node.
struct NodeInfo {
    uint32_t num = 0;
    char longName[25] = "";
    char shortName[5] = "";
    uint32_t lastHeard = 0; // seconds since 1970, 0 if never
    float snr = 0;
    bool hasSnr = false;
    int8_t hops = -1; // -1 unknown
    uint8_t channel = 0;
    uint16_t hw = 0;
    uint8_t role = 0;
    bool favorite = false, ignored = false, muted = false, viaMqtt = false, hasKey = false, unmessageable = false;
    // Filled only when asked for the full record
    bool hasPos = false;
    int32_t lat = 0, lon = 0, alt = 0; // 1e-7 degrees, metres
    uint32_t posTime = 0;
    bool hasMetrics = false;
    int battery = -1; // percent, 101 = powered
    float voltage = 0, chUtil = 0, airUtil = 0;
    uint32_t uptime = 0;
    char status[81] = "";
};

enum class NodeAction : uint8_t { Message, Traceroute, RequestPosition, RequestInfo, Favorite, Mute, Ignore, Remove };

class NodesBackend
{
  public:
    virtual ~NodesBackend() = default;
    virtual int count() = 0;                                       // nodes in the database, ours included
    virtual bool node(int index, NodeInfo &out, bool full) = 0;    // false for our own node or a gap
    virtual bool find(uint32_t num, NodeInfo &out, bool full) = 0; // by node number
    virtual uint32_t now() = 0;                                    // seconds since 1970, 0 if the time is unknown
    virtual bool ourPosition(int32_t &lat, int32_t &lon) = 0;
    virtual bool imperial() = 0;
    // Returns a short note on what happened, e.g. "request sent" or why it could not be done.
    virtual void act(uint32_t num, NodeAction a, char *note, size_t n) = 0;
    // The latest traceroute to num, or "" if none: one line per hop, separated by '\n'.
    virtual void traceroute(uint32_t num, char *buf, size_t n) = 0;
    // Broadcasts our node info asking every node in range to answer with theirs. Note says what happened.
    virtual void scan(char *note, size_t n) = 0;
};

class Nodes
{
  public:
    explicit Nodes(NodesBackend &backend) : _backend(backend) {}

    void open();
    void openNode(uint32_t num) // straight to one node's details
    {
        _detail = true;
        _detailNum = num;
        _dIndex = _dTop = 0;
    }
    bool input(Key k, char c, uint32_t now); // false: leave the nodes screen
    void draw(lgfx::LGFXBase &g, uint32_t now);
    bool animating(uint32_t now) const;
    int depth() const { return _detail ? 1 : 0; }
    // A node whose chat the user asked to open, once; 0 if none
    uint32_t takeChatRequest()
    {
        const uint32_t n = _chatRequest;
        _chatRequest = 0;
        return n;
    }

    // For tests
    int shown() const { return _count; }
    uint32_t selectedNode() const { return _index > 0 && _index <= _count ? _nums[_index - 1] : 0; }
    const char *notice() const { return _notice.text; }

  private:
    void refresh(uint32_t now);
    void drawList(lgfx::LGFXBase &g, uint32_t now);
    void drawDetail(lgfx::LGFXBase &g, uint32_t now);
    int detailRows(const NodeInfo &n, char labels[][24], char values[][64], int max, bool *action);
    void activateDetail(uint32_t now);

    NodesBackend &_backend;
    static constexpr int MAX = 512;
    uint32_t _nums[MAX];
    // Scratch for sorting and for the detail page, kept in the object so it lives wherever the object does
    uint32_t _heard[MAX];
    uint8_t _fav[MAX];
    char _labels[40][24], _values[40][64];
    bool _action[40];
    int _count = 0, _total = 0, _online = 0;
    int _index = 0, _top = 0;
    char _filter[16] = "";
    uint32_t _refreshedAt = 0;
    bool _refreshed = false;

    bool _detail = false;
    uint32_t _detailNum = 0;
    int _dIndex = 0, _dTop = 0;
    bool _confirmRemove = false;
    uint32_t _chatRequest = 0;

    Notice _notice;
};

// Distance in metres and initial bearing in degrees between two points in 1e-7 degrees.
void distanceBearing(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, float &metres, float &bearing);
// "5 s", "3 min", "2 h", "4 d"
void ago(uint32_t seconds, char *buf, size_t n);
// "350 m" / "2.4 km", or feet and miles
void distanceText(float metres, bool imperial, char *buf, size_t n);

} // namespace pagerui
