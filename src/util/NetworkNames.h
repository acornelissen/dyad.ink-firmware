#pragma once

// The names this reader uses on a network. A product build sets its own with
// -DCROSSPOINT_MDNS_HOSTNAME=\"name\" and so on.

// Answers to <name>.local.
#ifndef CROSSPOINT_MDNS_HOSTNAME
#define CROSSPOINT_MDNS_HOSTNAME "crosspoint"
#endif

// The hotspot's network name.
#ifndef CROSSPOINT_AP_SSID
#define CROSSPOINT_AP_SSID "CrossPoint-Reader"
#endif

// What routers list this reader as, before its MAC address. A macro, as the
// caller sizes a buffer from it. Letters, digits and hyphens only.
#ifndef CROSSPOINT_WIFI_HOSTNAME_PREFIX
#define CROSSPOINT_WIFI_HOSTNAME_PREFIX "CrossPoint-Reader-"
#endif

inline constexpr const char* MDNS_HOSTNAME = CROSSPOINT_MDNS_HOSTNAME;
