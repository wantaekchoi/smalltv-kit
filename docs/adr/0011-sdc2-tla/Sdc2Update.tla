---------------------------- MODULE Sdc2Update ----------------------------
\* The SDC2 board's life across installs, updates and resets (docs/adr/0011, lib/core/src/stock_guard.*,
\* src/hal/esp32/app_main.cpp, src/net/screen_api.cpp). The question: can any order of resets, saves and
\* procedure steps leave a device that only opening the case can bring back?
\* Run: java -cp tla2tools.jar tlc2.TLC -config <A|B|C|D>.cfg -deadlock Sdc2Update.tla  (2026-12-21, 11-14 states)
\*   A FormatOk=F Mountable=T  holds    B FormatOk=F Mountable=F  holds
\*   C BadImage=T  violated: an image that stops before StockGuard::boot is started by every reset (README: opened case)
\*   D FormatOk=T Mountable=F  violated: one save formats the seller volume, the next way back breaks it - why
\*     boards/juzipi_sdc2/board.h keeps kFsFormatOk false
EXTENDS Naturals

CONSTANTS
  FormatOk,      \* board::kFsFormatOk: may a save format a volume we cannot mount (H3); juzipi_sdc2 says FALSE
  Mountable,     \* our LittleFS mounts the seller's volume (fs "stock"/"shared" in /api/diag)
  BadImage       \* an uploaded image may stop before StockGuard::boot runs

VARIABLES
  otadata,       \* the slot the next boot starts: "stock" | "kit"
  running,       \* "off" | "stock" | "kit"
  guard,         \* kit's StockGuard: "none" | "Trial" | "Kept" | "Leaving"
  img,           \* kit slot: "none" | "good" | "bad"
  fs,            \* the seller's volume: "intact" | "formatted"
  wifi,          \* the seller's Wi-Fi in NVS: "saved" | "erased"
  okFor          \* kit's unbroken healthy time, in steps of the 3-minute window (0..1)

vars == <<otadata, running, guard, img, fs, wifi, okFor>>

Init == /\ otadata = "stock" /\ running = "stock" /\ guard = "none" /\ img = "none"
        /\ fs = "intact" /\ wifi = "saved" /\ okFor = 0

\* Any reset: power cut, crash, watchdog, restart. The next boot starts what otadata names.
Reset == /\ running # "off"
         /\ running' = "off" /\ guard' = "none" /\ okFor' = 0
         /\ UNCHANGED <<otadata, img, fs, wifi>>

\* Observed 12-21 (.101): the first seller boot after POST /api/stock showed its Wi-Fi setup screen with no AP; one
\* power cycle later it was back on the home network. Reset covers that step.
\* The seller firmware: with its volume formatted it never joins a network nor opens its AP (.97, 12-12).
StockUp   == fs = "intact" /\ wifi = "saved"
StockAP   == fs = "intact" /\ wifi = "erased"

Boot == /\ running = "off"
        /\ IF otadata = "stock"
             THEN running' = "stock" /\ UNCHANGED <<otadata, guard, img, fs, wifi, okFor>>
           ELSE IF img = "bad"
             THEN UNCHANGED vars              \* stops before StockGuard::boot; every reset starts it again
           ELSE /\ running' = "kit" /\ guard' = "Trial"
                /\ otadata' = "stock"          \* StockGuard::boot, first thing
                /\ \E w \in {wifi, "erased"} : wifi' = w   \* nvs_flash_init may erase NVS (README)
                /\ UNCHANGED <<img, fs, okFor>>

\* The user enters the home Wi-Fi on the seller firmware's AP.
UserWifi == /\ running = "stock" /\ StockAP /\ wifi' = "saved"
            /\ UNCHANGED <<otadata, running, guard, img, fs, okFor>>

\* The procedure: on the seller's update page, a new SDC2_smalltv.bin; the seller's updater points at it and restarts.
Upload == /\ running = "stock" /\ StockUp
          /\ \E i \in IF BadImage THEN {"good", "bad"} ELSE {"good"} : img' = i
          /\ otadata' = "kit" /\ running' = "off"
          /\ UNCHANGED <<guard, fs, wifi, okFor>>

\* StockGuard::step: online (kit uses the seller's saved Wi-Fi), clock and web fine for kConfirmS.
Healthy == /\ running = "kit" /\ guard = "Trial" /\ wifi = "saved" /\ okFor = 0 /\ okFor' = 1
           /\ UNCHANGED <<otadata, running, guard, img, fs, wifi>>
Confirm == /\ running = "kit" /\ guard = "Trial" /\ okFor = 1
           /\ otadata' = "kit" /\ guard' = "Kept"
           /\ UNCHANGED <<running, img, fs, wifi, okFor>>

\* POST /api/stock: StockGuard::toStock, then restart.
ToStock == /\ running = "kit" /\ guard \in {"Trial", "Kept"}
           /\ otadata' = "stock" /\ running' = "off" /\ guard' = "none" /\ okFor' = 0
           /\ UNCHANGED <<img, fs, wifi>>

\* A save (settings, screen, picture). A seller volume that mounts gets our own file names only, after its backup
\* (ADR-0011 "FS 공유"): the seller's files stay, so fs stays "intact" (assumed, not modelled: the seller reads the
\* volume after our writes); one that does not mount is formatted only when the board allows it (fsReady).
Save == /\ running = "kit"
        /\ fs' = IF ~Mountable /\ FormatOk THEN "formatted" ELSE fs
        /\ UNCHANGED <<otadata, running, guard, img, wifi, okFor>>

Next == Reset \/ Boot \/ UserWifi \/ Upload \/ Healthy \/ Confirm \/ ToStock \/ Save
Spec == Init /\ [][Next]_vars

\* Reachable without the case: the seller firmware works (on the network or with its AP), or kit is kept and online.
Reachable == \/ (otadata = "stock" /\ (StockUp \/ StockAP))
             \/ (otadata = "kit" /\ img = "good" /\ guard \in {"none", "Kept"} /\ wifi = "saved")
             \/ (otadata = "kit" /\ img = "good" /\ running = "off")
             \/ (running = "kit" /\ guard = "Trial")

NeverCase == Reachable
=============================================================================
