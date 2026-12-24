#include <Arduino.h>
#include <LittleFS.h>
#include <string.h>
#include "screen_api.h"
#include "board.h"
#include "screen_file.h"
#include "write_guard.h"
#include "feature_api.h"
#include "shared_fs.h"

static ESP8266WebServer* g_srv;
static Screen* g_cur;
static void (*g_onChanged)();
static bool g_mounted, g_formatted, g_fromFile;
static bool g_foreign;   // ESP32: the volume mounted without our marker = the seller's, mounted and shared, never formatted
#if defined(ESP32)
static bool g_backedUp;  // g_foreign: a full GET /api/stock/fs was sent once (kShared is on the volume)
static const char kShared[] = "/smalltv.shared";
static const char* sharedName() { return sharedFsName(g_backedUp, LittleFS.totalBytes(), LittleFS.usedBytes()); }
static bool mounted() { return g_mounted; }   // LittleFsOps (below)
static void keepAlive(WiFiClient& c) { keepAlive(c, 5, 2, 3); }
static void feedLoop() { feedLoopWDT(); }   // a whole upload is read in one loop turn, longer than the watchdog's 15 s on a weak Wi-Fi

void fsBackedUp() {
  if (!g_foreign || g_backedUp) return;
  File m = LittleFS.open(kShared, "w");   // the first write of ours on the seller's volume, after its backup
  g_backedUp = m;
  m.close();
}
#else
static const char* sharedName() { return "stock"; }   // never called: g_foreign is set on ESP32 only
static bool mounted() { FSInfo i; return LittleFS.info(i); }   // info() is false when not mounted
static void keepAlive(WiFiClient& c) { c.keepAlive(5, 2, 3); }
static void feedLoop() {}   // the core does it in every yield()
#endif

static void sendJson(int code, const char* body) { g_srv->send(code, "application/json", body); }

// H3: the only place that formats (plan Ruling 2), on a write the user asked for (screen, a feature's file
// through core::fsWritable(), settings file), never at boot: an FS that did not mount is formatted when kFsFormatOk.
static bool fsReady() {
  if (board::kFsFormatOk && !g_mounted && !g_foreign) {
    g_mounted = LittleFS.format() && LittleFS.begin();
    g_formatted = g_mounted;
#if defined(ESP32)
    if (g_mounted) { File m = LittleFS.open("/smalltv.fs", "w"); m.close(); }   // ours (screenLoad)
#endif
  }
  if (g_foreign) return strcmp(sharedName(), "shared") == 0;   // the seller's volume: after a backup, with room left
  return g_mounted;
}

static bool parseDefault(Screen& cur, char* scratch) {
  strcpy_P(scratch, kScreenDefault);   // flash is read in words only: the parser needs it in RAM
  return screenParse(scratch, strlen(scratch), &cur) == ScrErr::Ok;
}

void screenLoad(Screen& cur, char* scratch) {
#if defined(ESP32)
  // The FS partition ("spiffs") holds the seller firmware's LittleFS (icons, fonts, web pages): it needs it after a
  // way back. Ours is marked by kClaimed; a volume that mounts without it is the seller's: it stays mounted and is
  // shared, never formatted, our own file names only, written only after its backup was read (fsBackedUp,
  // lib/core/src/shared_fs.h, docs/adr/0011). One that does not mount stays unmounted (kFsFormatOk is false).
  static const char kClaimed[] = "/smalltv.fs";
  g_mounted = LittleFS.begin(false);
  g_foreign = g_mounted && !LittleFS.exists(kClaimed);
  g_backedUp = g_foreign && LittleFS.exists(kShared);
#else
  LittleFSConfig cfg;
  cfg.setAutoFormat(false);
  LittleFS.setConfig(cfg);
  g_mounted = LittleFS.begin();
#endif
  g_fromFile = false;
  if (g_mounted) {
    File f = LittleFS.open("/screen.json", "r");
    size_t n = f ? f.size() : 0;
    if (f && n <= kScreenMax && (size_t)f.read((uint8_t*)scratch, n) == n)
      g_fromFile = screenParse(scratch, (uint32_t)n, &cur) == ScrErr::Ok;
  }
  if (!g_fromFile && !parseDefault(cur, scratch)) cur.n = 0;   // default is test-checked; bg-only screen if not
}

static void handleGet() {
  if (g_fromFile) {
    File f = LittleFS.open("/screen.json", "r");
    if (f) { g_srv->streamFile(f, "application/json"); return; }
  }
  g_srv->send_P(200, "application/json", kScreenDefault);
}

// Write to a temp file, then rename: a power cut leaves the old file or no file, never half of one.
static bool store(const String& body) {
  File f = LittleFS.open("/screen.tmp", "w");
  if (!f) return false;
  bool ok = f.write((const uint8_t*)body.c_str(), body.length()) == body.length();
  f.close();
  return ok && LittleFS.rename("/screen.tmp", "/screen.json");
}

static void handlePut() {
  if (denyWrite(*g_srv)) return;
  // ponytail: ESP8266WebServer reads the whole body before any handler runs, so this answers after
  // the read; a body larger than free heap closes the connection instead (core limit).
  const String& body = g_srv->arg("plain");
  if (body.length() > kScreenMax) { sendJson(413, "{\"error\":\"too_big\"}"); return; }
  Screen s;
  ScrDrop d;
  ScrErr e = screenParse(body.c_str(), body.length(), &s, &d);
  if (e != ScrErr::Ok) {
    char b[32];
    snprintf(b, sizeof b, "{\"error\":\"%s\"}", scrErrName(e));
    sendJson(400, b);
    return;
  }
  if (!fsReady() || !store(body)) { sendJson(500, "{\"error\":\"fs\"}"); return; }
  memcpy(g_cur, &s, sizeof s);
  g_fromFile = true;
  g_onChanged();
  // Items this build has no component for were left out: named (the first kScrDropNames) so a typo does not vanish.
  char b[48 + kScrDropNames * 24];
  int n = snprintf(b, sizeof b, "{\"saved\":true,\"fs\":\"%s\"", screenFsName());
  if (d.n) {
    n += snprintf(b + n, sizeof b - n, ",\"dropped\":[");
    for (uint8_t i = 0; i < d.n && i < kScrDropNames; i++)
      n += snprintf(b + n, sizeof b - n, "%s\"%.*s\"", i ? "," : "", d.len[i] < 20 ? (int)d.len[i] : 20, body.c_str() + d.at[i]);
    n += snprintf(b + n, sizeof b - n, "]");
  }
  snprintf(b + n, sizeof b - n, "}");
  sendJson(200, b);
}

void screenApiBegin(ESP8266WebServer& server, Screen& cur, void (*onChanged)()) {
  g_srv = &server; g_cur = &cur; g_onChanged = onChanged;
  server.on("/api/screen", HTTP_GET, handleGet);
  server.on("/api/screen", HTTP_PUT, handlePut);
}

namespace core {
bool fsMounted() { return g_mounted; }
bool fsWritable() { return fsReady(); }
}

const char* screenFsName() { return g_foreign ? sharedName() : g_formatted ? "formatted" : g_mounted ? "mounted" : "none"; }
bool screenFromFile() { return g_fromFile; }
uint8_t screenDropped() { return g_cur ? g_cur->dropped : 0; }

// Picture files (lib/core/src/asset.h). Here for the LittleFS.h link order (below). Each checked file stays open so
// the renderer's row reads are a seek and a read, not an open; LittleFS keeps a small cache per open file.
namespace {
// "/<slot name>.stv" (asset.h kAssetName, generated from the features).
struct AssetPath { char s[24]; explicit AssetPath(uint8_t id) { s[0] = '/'; strcpy_P(s + 1, kAssetName[id]); strcat(s, ".stv"); } };
File g_af[kAssetIds];
int assetFsRead(uint8_t id, uint32_t off, uint8_t* dst, uint16_t n) {
  File& f = g_af[id];
  return f && f.seek(off) ? (int)f.read(dst, n) : -1;
}
void assetOpen(uint8_t id, uint8_t* scratch, uint32_t cap) {
  g_af[id].close();
  assetSet(id, nullptr);
  AssetPath path(id);
  if (!g_mounted || !pgm_read_byte(kAssetName[id]) || !LittleFS.exists(path.s)) return;
  File f = LittleFS.open(path.s, "r");
  AssetCheck c;
  for (int k; f && (k = f.read(scratch, cap)) > 0 && c.got <= kAssetMaxFileB;) c.add(scratch, (uint32_t)k);
  AssetHead h;
  if (f && strcmp(c.end(&h), "ok") == 0 && assetSet(id, &h)) g_af[id] = f;
}

// An upload writes through its own slot of g_af (44 B a File): that file is off screen until the upload ends.
AssetCheck g_acCheck;
const char* g_acErr;
int8_t g_acId = -1;   // part being streamed, -1 none yet
void (*g_acSaved)();

int8_t assetId(const String& name) {
  for (uint8_t i = 0; i < kAssetIds; i++)
    if (name.length() && strcmp_P(name.c_str(), kAssetName[i]) == 0) return (int8_t)i;
  return -1;
}

// The upload is over: with e "ok" its file replaces the old one; the slot shows the file there is. Returns e, or "fs".
const char* acEnd(const char* e) {
  if (g_acId >= 0) {
    g_af[g_acId].close();
    if (strcmp(e, "ok") == 0 && !LittleFS.rename("/asset.tmp", AssetPath((uint8_t)g_acId).s)) e = "fs";
    if (g_mounted) LittleFS.remove("/asset.tmp");
    uint8_t sb[256];
    assetOpen((uint8_t)g_acId, sb, sizeof sb);   // the new file, or the old one again
  }
  g_acErr = nullptr; g_acId = -1; g_acCheck = AssetCheck();
  return e;
}

void acChunk() {
  HTTPUpload& u = g_srv->upload();
  feedLoop();
  switch (u.status) {
    case UPLOAD_FILE_START:
      if (g_acId >= 0 || g_acErr) break;   // only the first part counts
      g_acId = assetId(u.name);
      keepAlive(g_srv->client());
      g_acCheck = AssetCheck();
      g_acErr = g_acId < 0 ? "name" : !headerOk(*g_srv) ? "header" : !hostOk(*g_srv) ? "host" : !fsReady() ? "fs" : nullptr;
      if (!g_acErr) {
        g_af[g_acId].close();
        assetSet((uint8_t)g_acId, nullptr);
        g_af[g_acId] = LittleFS.open("/asset.tmp", "w");
        if (!g_af[g_acId]) g_acErr = "fs";
      }
      break;
    case UPLOAD_FILE_WRITE:
      if (g_acErr || g_acId < 0) break;
      g_acCheck.add(u.buf, u.currentSize);
      if (g_acCheck.got > kAssetMaxFileB) { g_acErr = "size"; break; }
      if (g_af[g_acId].write(u.buf, u.currentSize) != u.currentSize) g_acErr = "fs";
      break;
    case UPLOAD_FILE_END: break;
    case UPLOAD_FILE_ABORTED: acEnd("aborted"); break;   // the client went: no acDone follows
  }
}

void acReply(const char* e) {
  if (strcmp(e, "ok") == 0) { g_acSaved(); sendJson(200, "{\"saved\":true}"); return; }
  char b[40];
  snprintf(b, sizeof b, "{\"error\":\"%s\"}", e);
  sendJson(strcmp(e, "header") == 0 || strcmp(e, "host") == 0 ? 403 : strcmp(e, "fs") == 0 ? 500 : 400, b);
}

void acDone() {
  AssetHead h{};
  const char* e = g_acErr ? g_acErr : g_acId < 0 ? "no_file" : g_acCheck.end(&h);
  if (strcmp(e, "ok") == 0 && g_acId >= 0 && (h.w > pgm_read_word(&kAssetMaxPx[g_acId]) || h.h > pgm_read_word(&kAssetMaxPx[g_acId]))) e = "range";
  acReply(acEnd(e));
}

void acDelete() {
  int8_t id = assetId(g_srv->arg("name"));
  const char* e = id < 0 ? "name" : !headerOk(*g_srv) ? "header" : !hostOk(*g_srv) ? "host" : !g_mounted ? "fs" : "ok";
  if (strcmp(e, "ok") == 0) {
    g_af[id].close();
    assetSet((uint8_t)id, nullptr);
    AssetPath path((uint8_t)id);
    if (LittleFS.exists(path.s) && !LittleFS.remove(path.s)) e = "fs";
  }
  acReply(e);
}
}  // namespace

void assetsLoad(uint8_t* scratch, uint32_t cap) {
  assetSource(assetFsRead);
  for (uint8_t i = 0; i < kAssetIds; i++) assetOpen(i, scratch, cap);
}

void assetRoutes(ESP8266WebServer& server, void (*onSaved)()) {
  g_acSaved = onSaved;
  server.on("/api/asset", HTTP_POST, acDone, acChunk);
  server.on("/api/asset", HTTP_DELETE, acDelete);
}

// Settings files for boards with kSettingsReady = AfterFsMount (src/net/littlefs_ops.h). Here, not in its own
// .cpp: a new file that includes LittleFS.h reorders the library link and moves code in the image. Boards
// that do not use it lose it to --gc-sections.
#include "littlefs_ops.h"

int LittleFsOps::read(const char* path, uint32_t off, uint8_t* buf, uint32_t n) {
  if (!mounted()) return -2;
  if (!LittleFS.exists(path)) return -1;
  File f = LittleFS.open(path, "r");
  if (!f) return -2;
  if (off > f.size()) return 0;
  if (!f.seek(off)) return -2;
  return (int)f.read(buf, n);
}

bool LittleFsOps::write(const char* path, const uint8_t* buf, uint32_t n) {
  if (!fsReady()) return false;   // a settings save on an FS that did not mount formats it (H3)
  File f = LittleFS.open(path, "w");
  if (!f) return false;
  bool ok = f.write(buf, n) == n;
  f.close();
  return ok;
}

bool LittleFsOps::rename(const char* from, const char* to) { return LittleFS.rename(from, to); }
bool LittleFsOps::remove(const char* path) { return !LittleFS.exists(path) || LittleFS.remove(path); }
