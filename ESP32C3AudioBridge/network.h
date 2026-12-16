#pragma once
#include <WiFiUdp.h>
#include <time.h>

#ifdef JARVICE_WG
#include <WireGuard-ESP32.h>
#if __has_include("vpn.h")
#include "vpn.h"
#else
#error "Create vpn.h"
#endif

static WireGuard vpn;

inline void startClock() {
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
}

inline void maintainVpn() {
  static unsigned long nextAttempt = 0;
  if (WiFi.status() != WL_CONNECTED) {
    if (vpn.is_initialized()) vpn.end();
    return;
  }
  if (vpn.is_initialized() || time(nullptr) < 1700000000 ||
      int32_t(millis() - nextAttempt) < 0) return;
  nextAttempt = millis() + 30000;
  IPAddress local;
  if (local.fromString(WG_ADDRESS) && strlen(WG_PRIVATE) == 44 && strlen(WG_PUBLIC) == 44) {
    vpn.begin(local, WG_PRIVATE, WG_HOST, WG_PUBLIC, WG_PORT);
  }
}

// Only allow the configured literal VPN address. Never fall back to a public bridge.
inline bool vpnReady() {
  IPAddress destination;
  if (!destination.fromString(WG_BRIDGE_IP) ||
      (uint32_t(destination) & uint32_t(WiFi.subnetMask())) ==
      (uint32_t(WiFi.localIP()) & uint32_t(WiFi.subnetMask()))) return false;
  return vpn.is_initialized() &&
         String(BRIDGE_URL).startsWith(String("http://") + WG_BRIDGE_IP + ":");
}
#else
inline void startClock() {}
inline void maintainVpn() {}
inline bool vpnReady() { return WiFi.status() == WL_CONNECTED; }
#endif

inline bool wakePc() {
#ifdef PC_WOL_MAC
  static const uint8_t mac[] = PC_WOL_MAC;
  static_assert(sizeof(mac) == 6, "PC_WOL_MAC must have 6 bytes");
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiUDP udp;
  uint8_t packet[102];
  memset(packet, 0xff, 6);
  for (int i = 0; i < 16; ++i) memcpy(packet + 6 + 6*i, mac, 6);
  if (!udp.beginPacket(WiFi.broadcastIP(), 9)) return false;
  return udp.write(packet, sizeof(packet)) == sizeof(packet) && udp.endPacket() == 1;
#else
  return false;
#endif
}
