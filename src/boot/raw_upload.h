#pragma once
#include <ESP8266WebServer.h>
// GET path: upload form (field "firmware", .bin only). POST path: writes a raw image
// (first byte 0xE9) to the update area and restarts. Anything else (gzip included) is
// rejected with 400 before Update.begin, nothing is written and the device keeps running.
// No filesystem upload.
void rawUploadRoutes(ESP8266WebServer& s, const char* path);
