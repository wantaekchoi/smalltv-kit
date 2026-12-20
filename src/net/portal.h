#pragma once
#include <stdint.h>
#include <ESP8266WebServer.h>
// Setup portal: AP "SmallTV-Setup" (password SETUP_AP_PASS, not the recovery one: its QR is on screen) + DNS catch-all.
// Routes answer only while open and only to clients on the AP side; no X-SmallTV header.
void portalRoutes(ESP8266WebServer& server);
void portalOpen();
void portalClose();
void portalLoop();
uint8_t portalClients();
bool portalSubmitted();   // a network was saved through the portal since boot
