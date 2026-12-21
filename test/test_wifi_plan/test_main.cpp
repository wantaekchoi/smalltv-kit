#include <unity.h>
#include "wifi_plan.h"

void setUp() {}
void tearDown() {}

static WifiIn in(bool saved, bool conn, uint8_t cl, uint32_t now) { WifiIn i; i.hasSaved = saved; i.connected = conn; i.portalClients = cl; i.nowMs = now; return i; }
static WifiPlan portal(uint32_t now, bool saved = true) {
  WifiPlan p; p.step(in(saved, false, 0, now));
  if (saved) p.step(in(true, false, 0, now + WifiPlan::kConnectMs));
  return p;
}

void no_saved_goes_portal_now()        { WifiPlan p; TEST_ASSERT_TRUE(p.step(in(false,false,0,0))); TEST_ASSERT(p.mode==WifiMode::Portal); }
void connecting_to_online()            { WifiPlan p; TEST_ASSERT_FALSE(p.step(in(true,false,0,10))); TEST_ASSERT_TRUE(p.step(in(true,true,0,20))); TEST_ASSERT(p.mode==WifiMode::Online); }
void connect_timeout_opens_portal() {
  WifiPlan p; p.step(in(true,false,0,0)); TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_FALSE(p.step(in(true,false,0,179999))); TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_TRUE(p.step(in(true,false,0,180000)));  TEST_ASSERT(p.mode==WifiMode::Portal);
}
void portal_closes_when_connected() {
  WifiPlan p = portal(0); TEST_ASSERT(p.mode==WifiMode::Portal);
  TEST_ASSERT_TRUE(p.step(in(true,true,1,190000))); TEST_ASSERT(p.mode==WifiMode::Online);
}
void portal_held_while_client() {
  WifiPlan p = portal(0);                                   // Portal since 180000
  TEST_ASSERT_FALSE(p.step(in(true,false,1,180000)));
  TEST_ASSERT_FALSE(p.step(in(true,false,1,400000))); TEST_ASSERT(p.mode==WifiMode::Portal);
  TEST_ASSERT_FALSE(p.step(in(true,false,0,400001)));       // last client seen at 400000
  TEST_ASSERT_FALSE(p.step(in(true,false,0,699999))); TEST_ASSERT(p.mode==WifiMode::Portal);
  TEST_ASSERT_TRUE(p.step(in(true,false,0,700000)));  TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_EQUAL_UINT32(700000, p.sinceMs);
}
void portal_idle_counts_from_open() {
  WifiPlan p = portal(0);                                   // opened at 180000, no client ever
  TEST_ASSERT_FALSE(p.step(in(true,false,0,479999)));
  TEST_ASSERT_TRUE(p.step(in(true,false,0,480000))); TEST_ASSERT(p.mode==WifiMode::Connecting);
}
void portal_no_saved_never_times_out() {
  WifiPlan p = portal(0, false); TEST_ASSERT(p.mode==WifiMode::Portal);
  TEST_ASSERT_FALSE(p.step(in(false,false,0,1000000000))); TEST_ASSERT(p.mode==WifiMode::Portal);
}
void online_drop_reconnects() {
  WifiPlan p; p.step(in(true,true,0,5)); TEST_ASSERT(p.mode==WifiMode::Online);
  TEST_ASSERT_FALSE(p.step(in(true,true,0,100)));
  TEST_ASSERT_TRUE(p.step(in(true,false,0,5000))); TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_EQUAL_UINT32(5000, p.sinceMs);
}
void millis_wrap() {
  WifiPlan p; p.step(in(true,false,0,0xFFFFF000u));
  TEST_ASSERT_TRUE(p.step(in(true,false,0,0x0002B000u))); TEST_ASSERT(p.mode==WifiMode::Portal);
}

void first_step_nonzero_now() {
  WifiPlan p; TEST_ASSERT_FALSE(p.step(in(true,false,0,70000))); TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_FALSE(p.step(in(true,false,0,249999))); TEST_ASSERT(p.mode==WifiMode::Connecting);
  TEST_ASSERT_TRUE(p.step(in(true,false,0,250000)));  TEST_ASSERT(p.mode==WifiMode::Portal);
}

// A saved network that does not answer is asked again every kRetryMs while Connecting, never in the portal or online.
void retry_while_connecting() {
  WifiPlan p; p.step(in(true,false,0,1000));
  TEST_ASSERT_FALSE(p.retryDue(1000)); TEST_ASSERT_FALSE(p.retryDue(30999));
  TEST_ASSERT_TRUE(p.retryDue(31000)); TEST_ASSERT_FALSE(p.retryDue(31001));   // once each
  TEST_ASSERT_FALSE(p.retryDue(60999)); TEST_ASSERT_TRUE(p.retryDue(61000));
  p.step(in(true,true,0,70000)); TEST_ASSERT_FALSE(p.retryDue(200000));        // online
  p.step(in(true,false,0,300000));                                             // dropped: counts from here
  TEST_ASSERT_FALSE(p.retryDue(329999)); TEST_ASSERT_TRUE(p.retryDue(330000));
  p.step(in(true,false,0,480000)); TEST_ASSERT(p.mode==WifiMode::Portal);
  TEST_ASSERT_FALSE(p.retryDue(600000));
}

// IP banner: shown kShowMs from the first Online since boot and from every Portal -> Online (a network
// was just saved); not after an ordinary reconnect; hidden at once when Online is left.
void ip_banner_first_online() {
  IpBanner b; TEST_ASSERT_FALSE(b.visible(0));
  b.onChange(WifiMode::Connecting, WifiMode::Online, 1000);
  TEST_ASSERT_TRUE(b.visible(1000)); TEST_ASSERT_TRUE(b.visible(1000 + IpBanner::kShowMs - 1));
  TEST_ASSERT_FALSE(b.visible(1000 + IpBanner::kShowMs)); TEST_ASSERT_FALSE(b.visible(1000));
}
void ip_banner_not_on_reconnect() {
  IpBanner b; b.onChange(WifiMode::Connecting, WifiMode::Online, 0);
  b.onChange(WifiMode::Online, WifiMode::Connecting, 50000);
  b.onChange(WifiMode::Connecting, WifiMode::Online, 60000);
  TEST_ASSERT_FALSE(b.visible(60000));
}
void ip_banner_after_portal() {
  IpBanner b; b.onChange(WifiMode::Connecting, WifiMode::Online, 0);
  b.onChange(WifiMode::Online, WifiMode::Connecting, 50000);
  b.onChange(WifiMode::Connecting, WifiMode::Portal, 110000);
  b.onChange(WifiMode::Portal, WifiMode::Online, 200000);
  TEST_ASSERT_TRUE(b.visible(200000)); TEST_ASSERT_FALSE(b.visible(210000));
}
void ip_banner_hidden_on_drop() {
  IpBanner b; b.onChange(WifiMode::Connecting, WifiMode::Online, 0);
  b.onChange(WifiMode::Online, WifiMode::Connecting, 3000);
  TEST_ASSERT_FALSE(b.visible(3000));
}
void ip_banner_millis_wrap() {
  IpBanner b; b.onChange(WifiMode::Connecting, WifiMode::Online, 0xFFFFF000u);
  TEST_ASSERT_TRUE(b.visible(0x00000100u)); TEST_ASSERT_FALSE(b.visible(0xFFFFF000u + IpBanner::kShowMs));
}

// The lease ran out and the router did not answer: lwIP takes a 169.254 address by itself and the SDK can still say
// connected. No server is reachable there, so it is a drop: the join, and with it DHCP, starts again.
static void link_local_address_is_a_drop() {
  TEST_ASSERT_TRUE(wifiUsable(true, 192, 168));
  TEST_ASSERT_FALSE(wifiUsable(true, 169, 254));
  TEST_ASSERT_TRUE(wifiUsable(true, 169, 253));
  TEST_ASSERT_FALSE(wifiUsable(true, 0, 0));
  TEST_ASSERT_FALSE(wifiUsable(false, 192, 168));
  WifiPlan p;
  p.step({true, wifiUsable(true, 192, 168), 0, 0});
  TEST_ASSERT_TRUE(p.mode == WifiMode::Online);
  TEST_ASSERT_TRUE(p.step({true, wifiUsable(true, 169, 254), 0, 1000}));
  TEST_ASSERT_TRUE(p.mode == WifiMode::Connecting);
  TEST_ASSERT_TRUE(p.retryDue(1000 + WifiPlan::kRetryMs));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(link_local_address_is_a_drop);
  RUN_TEST(no_saved_goes_portal_now); RUN_TEST(connecting_to_online); RUN_TEST(connect_timeout_opens_portal);
  RUN_TEST(portal_closes_when_connected); RUN_TEST(portal_held_while_client); RUN_TEST(portal_idle_counts_from_open);
  RUN_TEST(portal_no_saved_never_times_out); RUN_TEST(online_drop_reconnects); RUN_TEST(millis_wrap); RUN_TEST(first_step_nonzero_now); RUN_TEST(retry_while_connecting);
  RUN_TEST(ip_banner_first_online); RUN_TEST(ip_banner_not_on_reconnect); RUN_TEST(ip_banner_after_portal);
  RUN_TEST(ip_banner_hidden_on_drop); RUN_TEST(ip_banner_millis_wrap);
  return UNITY_END();
}
