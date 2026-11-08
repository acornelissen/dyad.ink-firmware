#pragma once

// The name this reader answers to as <name>.local. A product build sets its own
// with -DCROSSPOINT_MDNS_HOSTNAME=\"name\".
#ifndef CROSSPOINT_MDNS_HOSTNAME
#define CROSSPOINT_MDNS_HOSTNAME "crosspoint"
#endif

inline constexpr const char* MDNS_HOSTNAME = CROSSPOINT_MDNS_HOSTNAME;
