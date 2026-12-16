#pragma once
// WireGuard single IPv4 peer. Keep real values in ignored vpn.h.
constexpr char WG_ADDRESS[] = "10.44.0.2";
constexpr char WG_PRIVATE[] = "REPLACE_WITH_BOARD_PRIVATE_KEY";
constexpr char WG_PUBLIC[] = "REPLACE_WITH_PEER_PUBLIC_KEY";
constexpr char WG_HOST[] = "vpn.example.org";
constexpr uint16_t WG_PORT = 51820;
constexpr char WG_BRIDGE_IP[] = "10.44.0.1";
