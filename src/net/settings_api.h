#pragma once
#include <ESP8266WebServer.h>
#include "settings.h"
// GET /api/state, POST /api/settings (X-SmallTV: 1). `cur` is the loaded settings, kept in step.
// onSaved runs after a POST changed cur. scratch (kSettingsScratch bytes, lent: used only inside a request) holds the
// /api/state reply and its escaped strings.
static constexpr size_t kStateB = 832, kFacesB = 256;
static constexpr size_t kSettingsScratch = kStateB + sizeof(Settings::tz) * 6 + sizeof(Settings::city) * 6 + kFacesB;
void settingsApiBegin(ESP8266WebServer& server, SettingsStore& store, Settings& cur, void (*onSaved)(), char* scratch);
