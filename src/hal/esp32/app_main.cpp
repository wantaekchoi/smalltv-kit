// ESP32 boards' boot (env build_src_filter puts this in place of src/app_main.cpp, src/boot/ and src/hal/esp8266/: the
// ESP8266 recovery path, its ledger sector and raw /update have no meaning with two app slots). The way back is the
// image in the other slot, the one the running image replaced (lib/core/src/slot_guard.h, docs/adr/0011).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <time.h>
#include "app_main.h"
#include "app/normal.h"
#include "feature_api.h"
#include "net/screen_api.h"
#include "slot_guard.h"

namespace {
struct OtaSlots : SlotPort {
  // esp_ota_set_boot_partition verifies the image in the slot first, so a slot that does not hold a valid image is
  // never named. Built without CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE (platformio.ini): the entry is written
  // UNDEFINED, as the seller's updater writes it, so no bootloader ever aborts an image that does not confirm itself.
  bool bootOther() override {
    const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
    return p && esp_ota_set_boot_partition(p) == ESP_OK;
  }
  bool bootSelf() override { return esp_ota_set_boot_partition(esp_ota_get_running_partition()) == ESP_OK; }
};
OtaSlots g_slots;
SlotGuard g_guard(g_slots);

const char* stName() {
  switch (g_guard.state()) {
    case GuardSt::Trial: return "trial";
    case GuardSt::Kept: return "kept";
    case GuardSt::Updated: return "updated";
    case GuardSt::Unarmed: break;
  }
  return "unarmed";
}

// GET /api/stock: the guard (the name is from when the other slot always held the seller firmware).
uint32_t g_servedMs;   // last /api/stock GET answered, ours or from the LAN
void handleGet() {
  g_servedMs = millis();
  char b[96];
  snprintf(b, sizeof b, "{\"guard\":\"%s\",\"ok_since_s\":%lu,\"confirm_s\":%lu}", stName(),
           (unsigned long)g_guard.okSinceS(), (unsigned long)SlotGuard::kConfirmS);
  core::server().send(200, "application/json", b);
}

// A partition as it is, read only. true = every byte was read and handed to the connection.
bool sendPartition(const esp_partition_t* p) {
  ESP8266WebServer& s = core::server();
  static uint8_t buf[2048];
  s.setContentLength(p->size);
  s.send(200, "application/octet-stream", "");
  for (uint32_t off = 0; off < p->size; off += sizeof buf) {
    uint32_t n = p->size - off < sizeof buf ? p->size - off : sizeof buf;
    if (esp_partition_read(p, off, buf, n) != ESP_OK) return false;
    if (s.client().write(buf, n) != n) return false;   // the client went away (not chunked: setContentLength)
    feedLoopWDT();   // 2 MB over the LAN takes longer than the loop watchdog
  }
  return true;
}

// GET /api/stock/image: the other slot while it still holds the seller firmware (for archiving it; NVS is never sent).
// Ours = the same project name as the running image (esp_app_desc_t; the seller's SDC2 V1.2.x has an empty one):
// once our own update has overwritten app0 there is no seller image left to read, so 404 not_stock.
void handleImage() {
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr), *r = esp_ota_get_running_partition();
  esp_app_desc_t a, b;
  bool ours = p && esp_ota_get_partition_description(p, &a) == ESP_OK && esp_ota_get_partition_description(r, &b) == ESP_OK &&
              !strncmp(a.project_name, b.project_name, sizeof a.project_name);
  if (!p || p == r || ours) { core::server().send(404, "application/json", ours ? "{\"error\":\"not_stock\"}" : "{\"error\":\"stock_slot\"}"); return; }
  sendPartition(p);
}

// GET /api/stock/fs: the whole FS partition, the seller's LittleFS volume (kept, never formatted), raw: its backup
// before any write of ours (docs/adr/0011). Nothing writes it while this streams (one loop). Sent in full = our files may share it (fsBackedUp).
void handleFs() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
  if (!p) { core::server().send(404, "application/json", "{\"error\":\"fs_partition\"}"); return; }
  if (sendPartition(p)) fsBackedUp();
}

// Our own web server answers: a GET of /api/stock over loopback, one every kProbeMs (on .97 the station address
// never answered: ok_since_s stayed 0), or a GET of it from the LAN in the last kServedMs. The TCP handshake
// is lwIP's (the listen backlog), the answer comes from handleClient in a later loop, so nothing here waits on it.
constexpr uint32_t kProbeMs = 20000, kProbeWaitMs = 5000, kServedMs = 30000;
WiFiClient g_probe;
bool g_probing, g_webOk;
uint32_t g_probeMs;
void probeStep() {
  uint32_t now = millis();
  if (g_probing) {
    if (g_probe.available() >= 12) {
      char h[12];
      g_webOk = g_probe.read((uint8_t*)h, 12) == 12 && httpOk(h, 12);
    } else if (now - g_probeMs < kProbeWaitMs) return;
    else g_webOk = false;
    g_probe.stop();
    g_probing = false;
    return;
  }
  if (g_guard.state() != GuardSt::Trial || !core::online() || now - g_probeMs < kProbeMs) return;
  g_probeMs = now;
  if (!g_probe.connect(IPAddress(127, 0, 0, 1), 80, 1000)) { g_webOk = false; return; }
  g_probe.print("GET /api/stock HTTP/1.0\r\n\r\n");
  g_probing = true;
}
}  // namespace

void appSetup() {
  g_guard.boot();   // first: from here on any reset starts the other slot's image
  enableLoopWDT();  // a hang is a reset too (CONFIG_ESP_TASK_WDT_PANIC, platformio.ini)
  normalSetup(0);   // no boot ledger on this chip: /api/diag boots stays 0
  core::server().on("/api/stock", HTTP_GET, handleGet);
  core::server().on("/api/stock/image", HTTP_GET, handleImage);
  core::server().on("/api/stock/fs", HTTP_GET, handleFs);
}

void appLoop() {
  normalLoop();
  probeStep();
  static uint32_t last;
  if (millis() - last < 1000) return;
  last = millis();
  g_guard.step(GuardIn{last / 1000, core::online(), time(nullptr) >= core::kTimeValidFrom,
                       g_webOk || (g_servedMs && last - g_servedMs < kServedMs)});
}

bool slotHandOver() { return g_guard.handOver(); }   // src/hal/esp32/lan_update.cpp, after esp_ota_end
