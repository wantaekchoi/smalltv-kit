// lan_update.h on ESP32 boards whose seller firmware stays in the other app slot (src/net/lan_update.cpp is the
// ESP8266's). The only slot an update could go to is the seller's, which we never write (docs/adr/0011). So an update
// goes through the seller firmware: POST /api/stock, then the seller's POST /update_ota with the SDC2_*.bin the build
// makes. POST /update answers 409 "via_stock" and writes nothing.
#include "net/lan_update.h"

static const char* g_last = "none";

void lanUpdateRoutes(ESP8266WebServer& s) {
  s.on("/update", HTTP_GET, [&s] {
    s.send(200, "text/plain; charset=utf-8",
           "이 기기는 순정 펌웨어를 거쳐 업데이트해요: POST /api/stock (X-SmallTV: 1) 로 순정으로 돌아간 뒤 "
           "순정 업데이트 화면에 SDC2_ 로 시작하는 파일을 올리세요.");
  });
  s.on("/update", HTTP_POST, [&s] {
    g_last = "via_stock";
    s.send(409, "application/json", "{\"error\":\"via_stock\"}");
  });
}

const char* lanUpdateLast() { return g_last; }
