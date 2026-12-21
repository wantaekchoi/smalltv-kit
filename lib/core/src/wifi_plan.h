#pragma once
#include <stdint.h>

// Wi-Fi fallback state machine. Pure: the caller passes in observations, acts on the returned change.
enum class WifiMode { Connecting, Online, Portal };

// WifiIn.connected: joined and holding an address a server can be reached from. 169.254.x.x is what lwIP gives itself
// when DHCP does not answer; the SDK still says connected.
bool wifiUsable(bool joined, uint8_t ip0, uint8_t ip1);

struct WifiIn { bool hasSaved; bool connected; uint8_t portalClients; uint32_t nowMs; };

struct WifiPlan {
  WifiMode mode = WifiMode::Connecting;
  uint32_t sinceMs = 0;       // entry time of Connecting (portal idle uses lastClientMs)
  uint32_t lastClientMs = 0;  // last step with a portal client, or portal open
  uint32_t retryMs = 0;       // Connecting: entry time, then the last retry
  bool started = false;       // first step() latches sinceMs/lastClientMs/retryMs to now
  // 3 minutes: one bad join after an update is not a reason to ask for the network again (2026-12-16).
  static constexpr uint32_t kConnectMs = 180000, kRetryMs = 30000, kPortalIdleMs = 300000;
  // Connecting -> Online (connected) | Portal (!hasSaved at once, or kConnectMs elapsed)
  // Online -> Connecting (!connected)
  // Portal -> Online (connected) | Connecting (hasSaved, no clients for kPortalIdleMs)
  // Returns true when the mode changed (caller toggles AP / retries begin).
  bool step(const WifiIn& in);
  bool retryDue(uint32_t nowMs);   // Connecting for another kRetryMs: the caller begins the join again. True once each
};

// IP banner (normal.cpp): after a move to a new network the user needs the device's address. Shown for
// kShowMs from the first Online since boot and from every Portal -> Online (the portal just saved a
// network); an ordinary reconnect does not show it, leaving Online hides it at once.
struct IpBanner {
  bool everOnline = false, on = false;
  uint32_t fromMs = 0;
  static constexpr uint32_t kShowMs = 10000;
  void onChange(WifiMode from, WifiMode to, uint32_t nowMs);   // call with every change step() reports
  bool visible(uint32_t nowMs);
};
