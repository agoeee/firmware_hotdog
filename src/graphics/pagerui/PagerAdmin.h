// Applies MeshDog settings through the same admin messages the phone apps send.
#pragma once
#if defined(PAGER_UI)
#include "PagerSettings.h"

pagerui::SettingsBackend &pagerSettingsBackend();
#endif
