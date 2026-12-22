#pragma once
#include <functional>
#include <map>
#include <ESP8266WiFi.h>

enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload { HTTPUploadStatus status; String name; size_t currentSize; uint8_t buf[2048]; };
enum HTTPMethod { HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE };

struct ESP8266WebServer {
  typedef std::function<void()> Fn;
  std::map<std::string, String> headers, args;
  std::map<std::string, std::pair<Fn, Fn>> routes;   // "<method> <path>": the handler, the upload handler
  HTTPUpload up;
  WiFiClient c;
  int code = 0;   // the last answer, 0 = none
  String body;

  String header(const char* k) { return headers[k]; }
  String arg(const char* k) { return args[k]; }
  HTTPUpload& upload() { return up; }
  WiFiClient& client() { return c; }
  void on(const char* path, HTTPMethod m, Fn h, Fn u = nullptr) { routes[std::to_string(m) + " " + path] = {h, u}; }
  void send(int k, const char*, const char* b) { code = k; body = b; }
  void send_P(int k, const char* t, const char* b) { send(k, t, b); }
  template <class F> void streamFile(F&, const char*) {}

  // One multipart POST of one file. The handler runs after the whole body, and not at all when the client went away
  // (_parseForm false: both cores).
  void post(const char* path, const char* part, const uint8_t* b, size_t n, bool cut = false) {
    auto& r = routes[std::to_string(HTTP_POST) + " " + path];
    code = 0;
    up.name = part;
    auto step = [&](HTTPUploadStatus s, size_t k) { up.status = s; up.currentSize = k; r.second(); };
    step(UPLOAD_FILE_START, 0);
    for (size_t at = 0; at < n;) {
      size_t k = n - at < sizeof up.buf ? n - at : sizeof up.buf;
      memcpy(up.buf, b + at, k);
      at += k;
      step(UPLOAD_FILE_WRITE, k);
    }
    if (cut) { step(UPLOAD_FILE_ABORTED, 0); return; }
    step(UPLOAD_FILE_END, 0);
    r.first();
  }
};
