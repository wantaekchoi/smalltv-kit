#include <Arduino.h>
#include <ESP8266WebServer.h>
#include <Updater.h>
#include "raw_upload.h"
#include "boot_pins.h"
#include "image_check.h"

// Same flow as ESP8266HTTPUpdateServer-impl.h:76-140, except Update.begin waits for the
// first data chunk so the header can be checked before anything touches flash.
// (The core Updater also accepts gzip, so the library cannot refuse it.)
namespace {
// Idle: nothing decided in this request. Rejected/Writing: this request already chose.
// Done: an image is committed (eboot command set); terminal until the restart, because a
// second Update.begin would overwrite the staged image while eboot is set to copy it.
// The eboot command lives in RTC memory (0x60001200) and is lost on power-off, so only a
// restart installs the committed image; a power cycle boots the old one.
enum class St : uint8_t { Idle, Rejected, Writing, Done };
St g_st = St::Idle;

void onChunk(ESP8266WebServer& s) {
  HTTPUpload& u = s.upload();
  // Only the "firmware" part counts. START is honoured only from Idle: a second file part
  // in the same multipart POST must not begin a new update after the first one's END.
  if (u.status != UPLOAD_FILE_ABORTED && u.name != "firmware") return;
  switch (u.status) {
    case UPLOAD_FILE_START:
      break;  // decision waits for the first data chunk
    case UPLOAD_FILE_WRITE:
      if (g_st == St::Idle) {
        // The first chunk is 2048 bytes unless the whole file is smaller; the check needs 8.
        if (!imageHeaderOk(u.buf, u.currentSize)) {
          g_st = St::Rejected;
          break;
        }
        g_st = St::Writing;
        Update.begin((ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000, U_FLASH);
      }
      if (g_st == St::Writing && !Update.hasError()) Update.write(u.buf, u.currentSize);
      break;
    case UPLOAD_FILE_END:
      // end(true) also cleans up after a begin/write error and then returns false.
      if (g_st == St::Writing && Update.end(true)) g_st = St::Done;
      break;
    case UPLOAD_FILE_ABORTED:
      // The server skips the POST handler after an abort, so reset here for the next
      // request. After Done, restart as the success path does so the committed image installs.
      if (g_st == St::Done) {
        bootPinsHigh();
        ESP.restart();
      }
      if (g_st == St::Writing) Update.end();  // no commit
      g_st = St::Idle;
      break;
  }
  esp_yield();
}

void onDone(ESP8266WebServer& s) {
  const St st = g_st;
  if (st != St::Done) g_st = St::Idle;  // next request starts fresh
  if (st == St::Rejected || st == St::Idle) {
    s.send(400, "text/plain", F("rejected: upload the raw firmware.bin (first byte 0xE9), not .gz"));
    return;
  }
  if (st != St::Done) {
    s.send(500, "text/plain", Update.getErrorString());
    return;
  }
  s.client().setNoDelay(true);
  s.send(200, "text/plain", F("ok, restarting"));
  delay(100);
  s.client().stop();
  bootPinsHigh();
  ESP.restart();
}
}  // namespace

void rawUploadRoutes(ESP8266WebServer& s, const char* path) {
  s.on(path, HTTP_GET, [&s] {
    s.send(200, "text/html",
           F("<form method=POST enctype=multipart/form-data>"
             "<input type=file name=firmware accept=.bin> <input type=submit value=Update>"
             "</form><p>raw firmware.bin only; .gz is rejected</p>"));
  });
  s.on(path, HTTP_POST, [&s] { onDone(s); }, [&s] { onChunk(s); });
}
