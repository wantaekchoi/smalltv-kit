#pragma once
#include <stdint.h>
#include <ESP8266WebServer.h>
#include "settings.h"
// GET /api/diag. `boots` is the value onBoot() returned this boot.
// scratch: the reply is built there (the caller lends its tile buffer; diag runs between draws).
void diagBegin(ESP8266WebServer& server, uint32_t boots, const SettingsStore& store, char* scratch, size_t cap);
