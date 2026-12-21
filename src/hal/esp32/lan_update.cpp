// lan_update.h on ESP32 boards with two app slots (src/net/lan_update.cpp is the ESP8266's), docs/adr/0011: the same
// POST /update contract (ADR-0010: X-SmallTV, X-Manifest, X-Board, Host; lib/core upload_session decides), written to
// the slot we do not run from (esp_ota_get_next_update_partition). The first time that is app0, which holds the
// seller firmware: the update overwrites it. After the commit the slot guard hands the next boot to the new image
// (app_main.cpp slotHandOver), which then has kConfirmS to keep itself, else the next boot is this one again.
#include <Arduino.h>
#include <esp_app_format.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include "net/lan_update.h"
#include "board.h"
#include "manifest.h"
#include "upload_session.h"
#include "net/write_guard.h"
#include "net/web_page.h"

#if !defined(FW_SEQ) || !defined(FW_BOARD)
#error "FW_SEQ and FW_BOARD come from tools/build_info.py"
#endif

bool slotHandOver();   // app_main.cpp: otadata -> the slot just written; the guard never points back

namespace {
UpSession g_s;
mbedtls_sha256_context g_sha;
esp_ota_handle_t g_ota;
bool g_open;   // esp_ota_begin succeeded and neither end nor abort has run
const char* g_last = "none";

// The first chunk: an ESP image for this chip (esp_ota_end verifies the whole image before the commit).
bool imageOk(const uint8_t* b, uint32_t n) {
  if (n < sizeof(esp_image_header_t)) return false;
  const esp_image_header_t* h = (const esp_image_header_t*)b;
  return h->magic == ESP_IMAGE_HEADER_MAGIC && h->chip_id == CONFIG_IDF_FIRMWARE_CHIP_ID;
}

void abortUpdate() {
  if (g_open) esp_ota_abort(g_ota);
  g_open = false;
}

void onChunk(ESP8266WebServer& s) {
  HTTPUpload& u = s.upload();
  if (u.status != UPLOAD_FILE_ABORTED && u.name != "firmware") return;
  switch (u.status) {
    case UPLOAD_FILE_START: {
      if (g_s.st != UpSt::Idle) break;   // a second part keeps the first decision
      bool hdr = headerOk(s);
      if (hdr && !hostOk(s)) { upFail(g_s, UpErr::Host); break; }
      Manifest m{};
      ManErr e = ManErr::Ok;
      if (hdr) {
        const String& bd = s.header("X-Board");   // another board's image is refused first: "board"
        const String& b = s.header("X-Manifest");
        e = manifestBoardOk(bd.c_str(), bd.length(), FW_BOARD) ? manifestCheck(b.c_str(), b.length(), FW_SEQ, board::kBinMax, &m)
                                                               : ManErr::Board;
      }
      upStart(g_s, hdr, e, m, imageOk);
      if (g_s.st != UpSt::Writing) break;
      // Erased sector by sector as it is written: an erase of the whole slot up front would outlast the loop watchdog.
      const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
      if (!p || g_s.size > p->size || esp_ota_begin(p, OTA_WITH_SEQUENTIAL_WRITES, &g_ota) != ESP_OK) { upFail(g_s, UpErr::Flash); break; }
      g_open = true;
      mbedtls_sha256_init(&g_sha);
      mbedtls_sha256_starts(&g_sha, 0);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      feedLoopWDT();   // the whole body is read inside one handleClient
      int32_t w = upChunk(g_s, u.buf, u.currentSize);
      if (w < 0) { abortUpdate(); break; }
      mbedtls_sha256_update(&g_sha, u.buf, u.currentSize);
      if (w > 0 && esp_ota_write(g_ota, u.buf, (size_t)w) != ESP_OK) { upFail(g_s, UpErr::Flash); abortUpdate(); }
      break;
    }
    case UPLOAD_FILE_END: {
      if (g_s.st != UpSt::Writing) break;
      uint8_t d[32];
      mbedtls_sha256_finish(&g_sha, d);
      bool ok = upEnd(g_s, d) && esp_ota_write(g_ota, &g_s.held, 1) == ESP_OK;
      if (ok) { g_open = false; ok = esp_ota_end(g_ota) == ESP_OK && slotHandOver(); }   // end() frees the handle either way
      if (ok) upCommitted(g_s);
      else { upFail(g_s, UpErr::Flash); abortUpdate(); }
      break;
    }
    case UPLOAD_FILE_ABORTED:
      // The server skips the POST handler after an abort. After a commit otadata already names the new image.
      if (g_s.st == UpSt::Done) ESP.restart();
      upFail(g_s, UpErr::Aborted);
      abortUpdate();
      g_last = upErrName(g_s);
      upReset(g_s);
      break;
  }
}

void onDone(ESP8266WebServer& s) {
  if (g_s.st == UpSt::Idle) upFail(g_s, !headerOk(s) ? UpErr::Header : !hostOk(s) ? UpErr::Host : UpErr::NoFile);
  abortUpdate();   // nothing open unless the server ended the part without END
  g_last = upErrName(g_s);
  char b[48];
  if (g_s.st == UpSt::Done) snprintf(b, sizeof b, "{\"ok\":true,\"seq\":%lu}", (unsigned long)g_s.seq);
  else snprintf(b, sizeof b, "{\"error\":\"%s\"}", g_last);
  s.send(upHttpCode(g_s), "application/json", b);
  if (g_s.st == UpSt::Done) {
    // A soft restart, as on the ESP8266 boards (scripts/lan-update.sh waits for the new fw_seq). ADR-0011 H1: if the
    // new image comes up without Wi-Fi it never confirms, and the power cycle that brings it back boots this one.
    s.client().setNoDelay(true);
    delay(100);
    s.client().stop();
    ESP.restart();
  }
  upReset(g_s);
}

// Before the form: what happens to the slots, and the way back (there is no recovery mode on this chip).
const char kWarn[] =
R"HTML(<title>SmallTV 펌웨어 업데이트</title>
<h1>펌웨어 업데이트</h1>
<div class=w><p>새 펌웨어는 지금 돌지 않는 앱 슬롯에 들어가요(처음 한 번은 판매자 펌웨어를 덮어써요). 올리다가 끊기거나 전원이 꺼져도 지금 펌웨어는 그대로예요. 재시작한 뒤 와이파이·시계·웹이 3분 동안 끊기지 않아야 새 펌웨어가 자리를 잡아요. 그 전에 멈추거나 전원이 꺼지면 다음 부팅은 지금 펌웨어예요. 재시작 뒤 네트워크에 나오지 않으면 전원을 뽑았다 꽂으세요.
<p lang=en>The new image goes to the app slot not running now (the first time, over the seller firmware). A cut upload or power cut leaves the current image as it is. After the restart the new image must keep Wi-Fi, the clock and the web up for 3 minutes to stay; a hang or power cut before that boots the current image again. If it does not show up on the network after the restart, unplug it and plug it back in.
<p><small>서명하지 않은 업데이트예요. 직접 빌드한 파일만 올리세요. / Unsigned: upload only images you built.</small></div>
)HTML";
}  // namespace

void lanUpdateRoutes(ESP8266WebServer& s) {
  s.on("/update", HTTP_GET, [&s] { sendPage(s, kWarn, kUpdatePage); });   // the form; it POSTs below
  s.on("/update", HTTP_POST, [&s] { onDone(s); }, [&s] { onChunk(s); });
}

const char* lanUpdateLast() { return g_last; }
