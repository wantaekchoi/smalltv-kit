#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "recovery.h"
#include "display/st7789.h"
#include "qr_render.h"
#include "recovery_qr.h"   // join QR for this AP + "SmallTV-Recovery" + "192.168.4.1/update", tools/wifi_qr.py (docs/adr/0004-recovery-screen-qr.md)
#ifdef REHEARSAL_UPLOAD
// Rehearsal image (Ruling 4): recovery stays T0's library updater, so a broken new
// handler can only break /update-test in normal mode, never the way back.
#include <ESP8266HTTPUpdateServer.h>
#else
#include "raw_upload.h"
#endif

#ifndef RECOVERY_AP_PASS
#error "RECOVERY_AP_PASS must come from secrets.env via tools/secrets.py"
#endif
static_assert(sizeof(RECOVERY_AP_PASS) - 1 >= 8 && sizeof(RECOVERY_AP_PASS) - 1 <= 63,
              "RECOVERY_AP_PASS must be 8..63 characters");

// The join screen, 1bpp from flash, in 2-row bands (960 B of stack, popped before the server loop).
static void __attribute__((noinline)) recoveryScreen() {
  uint16_t band[kScreenW * 2];
  displayBegin(SPI_HZ);
  for (int16_t y = 0; y < kScreenH; y += 2) {
    Rect r{0, y, kScreenW, 2};
    qrRender(RECOVERY_QR_BITS, RECOVERY_QR_W, RECOVERY_QR_H, r, band);
    displayPush(r, band);
  }
  displayBacklight(255);   // a phone camera needs contrast
}

// No STA, no settings. The screen comes after the AP and the server, so the upload is up even if the
// display does nothing. The caller has already run ledger.markHealthy().
void runRecovery() {
  static ESP8266WebServer server(80);

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("SmallTV-Recovery", RECOVERY_AP_PASS);

#ifdef REHEARSAL_UPLOAD
  static ESP8266HTTPUpdateServer updater;
  updater.setup(&server, "/update");
#else
  rawUploadRoutes(server, "/update");  // raw .bin only, no filesystem field
#endif
  server.on("/", HTTP_GET, [] {
    server.send(200, "text/html", F("SmallTV recovery &middot; <a href=\"/update\">/update</a>"));
  });
  server.begin();
  recoveryScreen();
  for (;;) {
    server.handleClient();
    yield();
  }
}
