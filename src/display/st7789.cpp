#include <Arduino.h>
#include <SPI.h>
#include "st7789.h"
#include "board.h"

// Pins: board::Display (boards/<name>/board.h, H1). Panel options below are the same on every board so
// far. SmallTV facts come from the PoC's smalltv-pomodoro/main.cpp, not its code:
// - SPI MODE3, no CS: main.cpp:5, :3683.
// - MADCTL 0x00: applyPanel builds (flip ? MX|MY : 0) | (bgr ? 0x08 : 0) (main.cpp:1167) and the
//   defaults are bgr 0, flip 0 (defaultSettings, main.cpp:157-158; field notes main.cpp:134-136).
//   Rotation 2 of the 240x240 panel has no row/column offset (main.cpp:1166 comment), so GRAM row = y.
// - INVON: main.cpp:1169 invertDisplay(cfg.invert) with default invert 1 ("padrão do painel IPS", main.cpp:135).
// - 80 MHz breaks the picture (main.cpp:149, :3684); the clock is a build flag (SPI_HZ).
// VCOMS is not written: without CMD2EN it is ignored and the NVM value applies (constraints.md).
using Pins = board::Display;
static constexpr uint8_t kDC = Pins::kDC, kRST = Pins::kRST, kBL = Pins::kBL;
static constexpr uint8_t kBlOn = 160;     // of 255; first light before the settings
static constexpr uint8_t kMadctl = 0x00;  // RGB, rotation 0, no offset
static constexpr bool kInvon = true;      // IPS panel
static uint32_t g_hz = 20000000;

static void cmd(uint8_t c) {
  digitalWrite(kDC, LOW);
  SPI.write(c);              // blocks until the byte is out
  digitalWrite(kDC, HIGH);   // DC idles HIGH: GPIO0 is a boot strap
}

static void cmd(uint8_t c, const uint8_t* d, uint8_t n) {
  cmd(c);
  for (uint8_t i = 0; i < n; i++) SPI.write(d[i]);
}

static void window(int16_t x, int16_t y, int16_t w, int16_t h) {
  uint16_t x1 = (uint16_t)(x + w - 1), y1 = (uint16_t)(y + h - 1);
  const uint8_t ca[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  const uint8_t ra[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  cmd(0x2A, ca, 4);   // CASET
  cmd(0x2B, ra, 4);   // RASET
  cmd(0x2C);          // RAMWR
}

void displaySetSpiHz(uint32_t spiHz) { g_hz = spiHz; }
uint32_t displaySpiHz() { return g_hz; }

void displayBegin(uint32_t spiHz) {
  g_hz = spiHz;
  pinMode(kBL, OUTPUT); digitalWrite(kBL, HIGH);   // dark until the glass is cleared
  pinMode(kDC, OUTPUT); digitalWrite(kDC, HIGH);
  pinMode(kRST, OUTPUT); digitalWrite(kRST, HIGH);
  if (Pins::kCS >= 0) { digitalWrite(Pins::kCS, LOW); pinMode(Pins::kCS, OUTPUT); }   // always selected
#if defined(ESP32)
  SPI.begin(Pins::kSCLK, -1, Pins::kMOSI, -1);   // any pins through the GPIO matrix (board.h)
#else
  SPI.begin();
#endif
  SPI.beginTransaction(SPISettings(g_hz, MSBFIRST, SPI_MODE3));   // SCK idles high before RESX
  digitalWrite(kRST, LOW); delay(1);      // RESX >= 10 us (ST p48)
  digitalWrite(kRST, HIGH); delay(120);   // 5 ms to ready, SLPOUT no sooner than 120 ms (ST p48-49)
  cmd(0x11); delay(5);                    // SLPOUT, 5 ms before the next command (ST p184)
  const uint8_t colmod = 0x55, madctl = kMadctl;
  cmd(0x3A, &colmod, 1);                  // 16 bit/pixel
  cmd(0x36, &madctl, 1);
  cmd(kInvon ? 0x21 : 0x20);      // INVON / INVOFF
  cmd(0x13);                              // NORON
  window(0, 0, kScreenW, kScreenH);
  static const uint8_t zero[64] = {};
  SPI.writePattern(zero, sizeof zero, (uint32_t)kScreenW * kScreenH * 2 / sizeof zero);
  cmd(0x29);                              // DISPON
  SPI.endTransaction();
#if !defined(ESP32)   // ESP32: LEDC, 8 bit at 1 kHz by default
  analogWriteRange(255);
  analogWriteFreq(1000);                  // timer PWM 100 Hz..1 kHz (DS p21); 20 kHz broke Wi-Fi
#endif
  displayBacklight(kBlOn);
}

#if defined(ESP32)
void displayBacklight(uint8_t level) { analogWrite(kBL, level ? 255 - level : 256); }   // active-low; 256 = high all the time
#else
void displayBacklight(uint8_t level) { analogWrite(kBL, 255 - level); }   // active-low
#endif

void displayPush(const Rect& r, const uint16_t* px) {
  if (r.w <= 0 || r.h <= 0) return;
  SPI.beginTransaction(SPISettings(g_hz, MSBFIRST, SPI_MODE3));
  window(r.x, r.y, r.w, r.h);
  uint8_t chunk[64];   // one SPI FIFO load
  uint32_t n = (uint32_t)r.w * (uint32_t)r.h;
  for (uint32_t i = 0; i < n;) {
    uint32_t k = 0;
    for (; k < sizeof chunk / 2 && i < n; k++, i++) { chunk[2 * k] = px[i] >> 8; chunk[2 * k + 1] = (uint8_t)px[i]; }
    SPI.writeBytes(chunk, 2 * k);
  }
  SPI.endTransaction();
}
