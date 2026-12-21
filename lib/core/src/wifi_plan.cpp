#include "wifi_plan.h"

bool wifiUsable(bool joined, uint8_t ip0, uint8_t ip1) { return joined && ip0 != 0 && !(ip0 == 169 && ip1 == 254); }

bool WifiPlan::step(const WifiIn& in) {
  const uint32_t now = in.nowMs;
  if (!started) { started = true; sinceMs = lastClientMs = retryMs = now; }
  switch (mode) {
    case WifiMode::Connecting:
      if (in.connected) { mode = WifiMode::Online; return true; }
      if (!in.hasSaved || now - sinceMs >= kConnectMs) { mode = WifiMode::Portal; lastClientMs = now; return true; }
      return false;
    case WifiMode::Online:
      if (!in.connected) { mode = WifiMode::Connecting; sinceMs = retryMs = now; return true; }
      return false;
    case WifiMode::Portal:
      if (in.portalClients > 0) lastClientMs = now;
      if (in.connected) { mode = WifiMode::Online; return true; }
      if (in.hasSaved && in.portalClients == 0 && now - lastClientMs >= kPortalIdleMs) {
        mode = WifiMode::Connecting; sinceMs = retryMs = now; return true;
      }
      return false;
  }
  return false;
}

bool WifiPlan::retryDue(uint32_t nowMs) {
  if (mode != WifiMode::Connecting || nowMs - retryMs < kRetryMs) return false;
  retryMs = nowMs;
  return true;
}

void IpBanner::onChange(WifiMode from, WifiMode to, uint32_t nowMs) {
  on = to == WifiMode::Online && (!everOnline || from == WifiMode::Portal);
  if (on) fromMs = nowMs;
  if (to == WifiMode::Online) everOnline = true;
}

bool IpBanner::visible(uint32_t nowMs) {
  if (on && nowMs - fromMs >= kShowMs) on = false;
  return on;
}
