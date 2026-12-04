// Node data and node actions for MeshDog, from the node database and the standard modules.
#include "configuration.h"

#if defined(PAGER_UI)
#include "MeshService.h"
#include "NodeDB.h"
#include "PagerAdmin.h"
#include "PagerNodes.h"
#include "PagerNodesBackend.h"
#include "gps/RTC.h"
#include "main.h"
#if !MESHTASTIC_EXCLUDE_GPS
#include "modules/PositionModule.h"
#endif
#include "modules/NodeInfoModule.h"
#if !MESHTASTIC_EXCLUDE_TRACEROUTE
#include "modules/TraceRouteModule.h"
#endif
#include <string.h>

namespace
{
using pagerui::NodeAction;
using pagerui::NodeInfo;

class FirmwareNodes : public pagerui::NodesBackend
{
  public:
    // Keep each result as the module announces it: it clears its own copy after a few seconds
    int onTraceEvent(const UIFrameEvent *)
    {
#if !MESHTASTIC_EXCLUDE_TRACEROUTE
        if (_traced && traceRouteModule && traceRouteModule->getRunState() == TRACEROUTE_STATE_RESULT)
            snprintf(_route, sizeof(_route), "%s", traceRouteModule->getResultText().c_str());
#endif
        return 0;
    }

    int count() override { return (int)nodeDB->getNumMeshNodes(); }

    bool node(int index, NodeInfo &out, bool full) override
    {
        const meshtastic_NodeInfoLite *n = nodeDB->getMeshNodeByIndex(index);
        if (!n || n->num == nodeDB->getNodeNum())
            return false;
        fill(*n, out, full);
        return true;
    }

    bool find(uint32_t num, NodeInfo &out, bool full) override
    {
        const meshtastic_NodeInfoLite *n = nodeDB->getMeshNode(num);
        if (!n)
            return false;
        fill(*n, out, full);
        return true;
    }

    uint32_t now() override { return getTime(); } // the clock last_heard is kept in

    bool ourPosition(int32_t &lat, int32_t &lon) override
    {
        if (!localPosition.latitude_i && !localPosition.longitude_i)
            return false;
        lat = localPosition.latitude_i;
        lon = localPosition.longitude_i;
        return true;
    }

    bool imperial() override { return config.display.units == meshtastic_Config_DisplayConfig_DisplayUnits_IMPERIAL; }

    void act(uint32_t num, NodeAction a, char *note, size_t n) override
    {
        const meshtastic_NodeInfoLite *node = nodeDB->getMeshNode(num);
        if (!node) {
            snprintf(note, n, "node not found");
            return;
        }
        meshtastic_AdminMessage m = meshtastic_AdminMessage_init_zero;
        switch (a) {
        case NodeAction::Traceroute:
#if !MESHTASTIC_EXCLUDE_TRACEROUTE
            if (!traceRouteModule) {
                snprintf(note, n, "traceroute is not available");
                return;
            }
            if (!_observing) { // results are announced through the module's UI events
                _traceObserver.observe(traceRouteModule);
                _observing = true;
            }
            if (traceRouteModule->startTraceRoute(num)) {
                _traced = num;
                _route[0] = 0;
                snprintf(note, n, "tracing...");
            } else {
                // Cooldown or a trace already running: the module says which
                const String &why = traceRouteModule->getBannerText().length() ? traceRouteModule->getBannerText()
                                                                               : traceRouteModule->getResultText();
                snprintf(note, n, "%s", why.length() ? why.c_str() : "traceroute busy, try again soon");
            }
#else
            snprintf(note, n, "traceroute is not in this build");
#endif
            return;
        case NodeAction::RequestPosition:
#if !MESHTASTIC_EXCLUDE_GPS
            if (positionModule && positionModule->sendOurPosition(num, true, node->channel))
                snprintf(note, n, "position requested");
            else if (!localPosition.latitude_i && !localPosition.longitude_i)
                snprintf(note, n, "needs a position of ours first (GPS fix or fixed position)");
            else
                snprintf(note, n, "could not send the request");
#else
            snprintf(note, n, "positions are not in this build");
#endif
            return;
        case NodeAction::RequestInfo:
            if (nodeInfoModule && nodeInfoModule->sendOurNodeInfo(num, true, node->channel))
                snprintf(note, n, "user info requested");
            else
                snprintf(note, n, "could not send the request");
            return;
        case NodeAction::Favorite: {
            const bool on = node->bitfield & NODEINFO_BITFIELD_IS_FAVORITE_MASK;
            m.which_payload_variant =
                on ? meshtastic_AdminMessage_remove_favorite_node_tag : meshtastic_AdminMessage_set_favorite_node_tag;
            if (on)
                m.remove_favorite_node = num;
            else
                m.set_favorite_node = num;
            snprintf(note, n, on ? "removed from favourites" : "added to favourites");
            break;
        }
        case NodeAction::Mute: {
            const bool on = node->bitfield & NODEINFO_BITFIELD_IS_MUTED_MASK;
            m.which_payload_variant = meshtastic_AdminMessage_toggle_muted_node_tag;
            m.toggle_muted_node = num;
            snprintf(note, n, on ? "unmuted" : "muted");
            break;
        }
        case NodeAction::Ignore: {
            const bool on = node->bitfield & NODEINFO_BITFIELD_IS_IGNORED_MASK;
            m.which_payload_variant =
                on ? meshtastic_AdminMessage_remove_ignored_node_tag : meshtastic_AdminMessage_set_ignored_node_tag;
            if (on)
                m.remove_ignored_node = num;
            else
                m.set_ignored_node = num;
            snprintf(note, n, on ? "no longer ignored" : "ignored");
            break;
        }
        case NodeAction::Remove:
            m.which_payload_variant = meshtastic_AdminMessage_remove_by_nodenum_tag;
            m.remove_by_nodenum = num;
            snprintf(note, n, "node removed");
            break;
        }
        if (!pagerSendAdmin(m))
            snprintf(note, n, "could not do that");
    }

    void traceroute(uint32_t num, char *buf, size_t n) override
    {
        buf[0] = 0;
#if !MESHTASTIC_EXCLUDE_TRACEROUTE
        if (!traceRouteModule || num != _traced)
            return;
        switch (traceRouteModule->getRunState()) {
        case TRACEROUTE_STATE_TRACKING:
            snprintf(buf, n, "tracing...");
            return;
        case TRACEROUTE_STATE_RESULT:
            // Keep it: the module clears its copy when the next trace starts
            snprintf(_route, sizeof(_route), "%s", traceRouteModule->getResultText().c_str());
            break;
        default:
            break;
        }
        snprintf(buf, n, "%s", _route);
#endif
    }

  private:
    static void fill(const meshtastic_NodeInfoLite &n, NodeInfo &o, bool full)
    {
        o = NodeInfo();
        o.num = n.num;
        strncpy(o.longName, n.long_name, sizeof(o.longName) - 1);
        strncpy(o.shortName, n.short_name, sizeof(o.shortName) - 1);
        o.lastHeard = n.last_heard;
        o.hasSnr = n.bitfield & NODEINFO_BITFIELD_HAS_SNR_MASK;
        o.snr = n.snr != 0 ? n.snr : n.snr_q4 / 4.0f;
        o.hops = n.has_hops_away ? (int8_t)n.hops_away : -1;
        o.channel = n.channel;
        o.hw = (uint16_t)n.hw_model;
        o.role = (uint8_t)n.role;
        o.favorite = n.bitfield & NODEINFO_BITFIELD_IS_FAVORITE_MASK;
        o.ignored = n.bitfield & NODEINFO_BITFIELD_IS_IGNORED_MASK;
        o.muted = n.bitfield & NODEINFO_BITFIELD_IS_MUTED_MASK;
        o.viaMqtt = n.bitfield & NODEINFO_BITFIELD_VIA_MQTT_MASK;
        o.unmessageable = n.bitfield & NODEINFO_BITFIELD_IS_UNMESSAGABLE_MASK;
        o.hasKey = n.public_key.size == 32;
        if (!full)
            return;
        meshtastic_PositionLite pos;
        if (nodeDB->copyNodePosition(n.num, pos) && (pos.latitude_i || pos.longitude_i)) {
            o.hasPos = true;
            o.lat = pos.latitude_i;
            o.lon = pos.longitude_i;
            o.alt = pos.altitude;
            o.posTime = pos.time;
        }
        meshtastic_DeviceMetrics m;
        if (nodeDB->copyNodeTelemetry(n.num, m)) {
            o.hasMetrics = true;
            o.battery = m.has_battery_level ? (int)m.battery_level : -1;
            o.voltage = m.has_voltage ? m.voltage : 0;
            o.chUtil = m.has_channel_utilization ? m.channel_utilization : 0;
            o.airUtil = m.has_air_util_tx ? m.air_util_tx : 0;
            o.uptime = m.has_uptime_seconds ? m.uptime_seconds : 0;
        }
        meshtastic_StatusMessage st;
        if (nodeDB->copyNodeStatus(n.num, st))
            strncpy(o.status, st.status, sizeof(o.status) - 1);
    }

    uint32_t _traced = 0;
    char _route[240] = "";
    bool _observing = false;
    CallbackObserver<FirmwareNodes, const UIFrameEvent *> _traceObserver{this, &FirmwareNodes::onTraceEvent};
};

} // namespace

pagerui::NodesBackend &pagerNodesBackend()
{
    static FirmwareNodes backend;
    return backend;
}
#endif
