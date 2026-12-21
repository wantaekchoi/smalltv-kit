#include <Arduino.h>
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <user_interface.h>
#include <bearssl/bearssl.h>
#include "lan_update.h"
#include "board.h"
#include "boot/boot_pins.h"
#include "manifest.h"
#include "upload_session.h"
#include "write_guard.h"
#include "web_page.h"

#if !defined(FW_SEQ) || !defined(FW_BOARD)
#error "FW_SEQ and FW_BOARD come from tools/build_info.py"
#endif

namespace {
constexpr uint32_t kBinMax = board::kBinMax;   // H4; gate.sh and tools/make_manifest.py read the same line
UpSession g_s;
br_sha256_context g_sha;
const char* g_last = "none";
bool g_sleepSaved;           // Update.begin sets NONE_SLEEP_T; put the old type back on abort
sleep_type_t g_sleep;
}  // namespace

// Every path that does not commit ends here: the Updater never holds the last byte before upEnd passed,
// so this end() aborts (Updater.cpp end(): unfinished -> reset, no eboot command).
static void abortUpdate() {
  if (Update.isRunning()) Update.end();
  if (g_sleepSaved) { wifi_set_sleep_type(g_sleep); g_sleepSaved = false; }
}

static void onChunk(ESP8266WebServer& s) {
  HTTPUpload& u = s.upload();
  if (u.status != UPLOAD_FILE_ABORTED && u.name != "firmware") return;
  switch (u.status) {
    case UPLOAD_FILE_START: {
      if (g_s.st != UpSt::Idle) break;   // a second part keeps the first decision
      // A Mac that vanishes mid-upload (sleep, Wi-Fi off) sends no FIN; without keepalive the server
      // would wait in _uploadReadByte forever, also while it drains a rejected body. Dead peer ->
      // connection aborted in about 11 s.
      s.client().keepAlive(5, 2, 3);
      bool hdr = headerOk(s);
      if (hdr && !hostOk(s)) { upFail(g_s, UpErr::Host); break; }
      Manifest m{};
      ManErr e = ManErr::Ok;
      if (hdr) {
        const String& bd = s.header("X-Board");   // another board's image is refused first: "board"
        const String& b = s.header("X-Manifest");
        e = manifestBoardOk(bd.c_str(), bd.length(), FW_BOARD) ? manifestCheck(b.c_str(), b.length(), FW_SEQ, kBinMax, &m)
                                                               : ManErr::Board;
      }
      upStart(g_s, hdr, e, m);
      if (g_s.st != UpSt::Writing) break;
      g_sleep = wifi_get_sleep_type();
      g_sleepSaved = true;
      if (!Update.begin(g_s.size, U_FLASH)) { upFail(g_s, UpErr::Flash); break; }
      br_sha256_init(&g_sha);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      int32_t w = upChunk(g_s, u.buf, u.currentSize);
      if (w < 0) { abortUpdate(); break; }
      br_sha256_update(&g_sha, u.buf, u.currentSize);
      if (w > 0 && Update.write(u.buf, (size_t)w) != (size_t)w) { upFail(g_s, UpErr::Flash); abortUpdate(); }
      break;
    }
    case UPLOAD_FILE_END: {
      if (g_s.st != UpSt::Writing) break;
      uint8_t d[32];
      br_sha256_out(&g_sha, d);
      if (upEnd(g_s, d) && Update.write(&g_s.held, 1) == 1 && Update.end()) upCommitted(g_s);
      else { upFail(g_s, UpErr::Flash); abortUpdate(); }
      break;
    }
    case UPLOAD_FILE_ABORTED:
      // The server skips the POST handler after an abort. After a commit the eboot command is already
      // set (RTC memory), so restart as the success path does rather than leave it for a later reset.
      if (g_s.st == UpSt::Done) { bootPinsHigh(); ESP.restart(); }
      upFail(g_s, UpErr::Aborted);
      abortUpdate();
      g_last = upErrName(g_s);
      upReset(g_s);
      break;
  }
}

static void onDone(ESP8266WebServer& s) {
  if (g_s.st == UpSt::Idle) upFail(g_s, !headerOk(s) ? UpErr::Header : !hostOk(s) ? UpErr::Host : UpErr::NoFile);
  abortUpdate();   // nothing running unless the server ended the part without END
  g_last = upErrName(g_s);
  char b[48];
  if (g_s.st == UpSt::Done) snprintf(b, sizeof b, "{\"ok\":true,\"seq\":%lu}", (unsigned long)g_s.seq);
  else snprintf(b, sizeof b, "{\"error\":\"%s\"}", g_last);
  s.send(upHttpCode(g_s), "application/json", b);
  if (g_s.st == UpSt::Done) {
    s.client().setNoDelay(true);
    delay(100);
    s.client().stop();
    bootPinsHigh();
    ESP.restart();
  }
  upReset(g_s);
}

void lanUpdateRoutes(ESP8266WebServer& s) {
  s.on("/update", HTTP_GET, [&s] { sendPage(s, kUpdateWarn, kUpdatePage); });   // the form; it POSTs below
  s.on("/update", HTTP_POST, [&s] { onDone(s); }, [&s] { onChunk(s); });
}

const char* lanUpdateLast() { return g_last; }
