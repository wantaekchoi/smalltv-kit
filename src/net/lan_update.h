#pragma once
#include <ESP8266WebServer.h>
// POST /update in normal mode (ADR-0010): X-SmallTV: 1, X-Manifest (base64, unsigned), X-Board (the
// build's custom_board; another board or none is 400 "board"), body = multipart field "firmware". The manifest is checked before Update.begin, so a bad one writes nothing.
// Commits only when the received size and SHA-256 equal the manifest and the image header passes
// (lib/core upload_session); then answers 200 and restarts. Anything else answers 4xx/5xx, aborts the
// update and keeps running. Host must be the device address (write_guard.h). The server must collect
// the X-SmallTV, X-Manifest, X-Board and Host headers.
//
// No feature poll or redraw runs during an upload: ESP8266WebServer reads the whole multipart body
// inside one handleClient() call (Parsing-impl.h _parseForm; _uploadReadByte only yield()s), so
// normalLoop's feature polls and displayLoop resume on the loop after the request ends or aborts.
// GET /update serves kUpdatePage (web_page.h), a browser form that sends this POST with these headers.
void lanUpdateRoutes(ESP8266WebServer& s);
const char* lanUpdateLast();   // /api/diag upd_last: result of the last request since boot, "none" before
