#pragma once
// ESP32 boards only (platformio.ini puts this directory on their include path): the kit and its features name the
// ESP8266 core's web server; the ESP32 core's has the same calls under another name (WebServer, HTTPUpload,
// send_P, sendContent_P, streamFile, upload()). The few that differ are #if ESP32 where they are used.
#include <WebServer.h>
#include <WiFi.h>
using ESP8266WebServer = WebServer;
#include <lwip/sockets.h>
// The ESP8266 WiFiClient::keepAlive(idle s, interval s, count): a peer that vanishes mid-upload is dropped.
inline void keepAlive(NetworkClient& c, int idle, int intv, int cnt) {
  int on = 1;
  c.setSocketOption(SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on);
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPINTVL, &intv, sizeof intv);
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof cnt);
}
