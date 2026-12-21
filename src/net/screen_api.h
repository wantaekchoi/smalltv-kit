#pragma once
#include <ESP8266WebServer.h>
#include "render.h"
#include "asset.h"
// Screen file on LittleFS (/screen.json). Boot never formats (plan Ruling 2); a write may (board::kFsFormatOk).

// Mounts LittleFS without auto-format and parses /screen.json into cur; on any failure parses the
// built-in kScreenDefault. scratch holds at least kScreenMax bytes (only used during the call).
void screenLoad(Screen& cur, char* scratch);
// GET /api/screen (the file in use), PUT /api/screen (X-SmallTV: 1, body = the file).
// onChanged runs after a PUT replaced cur.
void screenApiBegin(ESP8266WebServer& server, Screen& cur, void (*onChanged)());
// "mounted" | "none" | "formatted", or on ESP32 the seller's volume: "stock" | "shared" | "shared_full" (shared_fs.h)
const char* screenFsName();
void fsBackedUp();   // ESP32: a full GET /api/stock/fs was sent, the seller's volume may hold our files from now on
bool screenFromFile();        // false: the built-in default is on screen
uint8_t screenDropped();      // items of the screen in use this build has no component for (left out)

// Picture files /<slot name>.stv (lib/core/src/asset.h: a feature's slot and /picture.stv), on the volume screenLoad mounts. Load: checks
// each (scratch-sized reads) and hands the renderer the good ones; a missing or bad file leaves the built-in look.
void assetsLoad(uint8_t* scratch, uint32_t cap);
// POST /api/asset (X-SmallTV: 1, multipart part named after the slot = the file): checked while it streams to
// /asset.tmp, then renamed over the old one. DELETE /api/asset?name=<slot> removes it. onSaved runs after
// either changed what the renderer draws.
void assetRoutes(ESP8266WebServer& server, void (*onSaved)());
