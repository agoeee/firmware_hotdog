// The node database and node actions behind MeshDog's node screens.
#pragma once
#if defined(PAGER_UI)
#include "PagerNodes.h"

pagerui::NodesBackend &pagerNodesBackend();
void pagerTraceReply(const meshtastic_MeshPacket &p); // a traceroute reply addressed to us
#endif
