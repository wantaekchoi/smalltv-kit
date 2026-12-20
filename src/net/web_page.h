#pragma once
#include <pgmspace.h>
#include <ESP8266WebServer.h>
// The device's pages, one HTML string each in flash, no external resources. Every page goes out after kPageHead (the
// doctype, viewport and the one stylesheet: the shared colour roles of docs/reference/design-tokens.md, light or dark as the
// phone asks), so the style is in flash once.
extern const char kPageHead[] PROGMEM;
// The settings page served on GET / from the LAN side (T5).
extern const char kSettingsPage[] PROGMEM;
// GET /update in normal mode: browser form for POST /update (lan_update.h).
extern const char kUpdatePage[] PROGMEM;
// 200 text/html: kPageHead, then page (in flash), sent in chunks.
void sendPage(ESP8266WebServer& s, const char* page);
