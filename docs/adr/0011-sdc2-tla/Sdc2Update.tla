---------------------------- MODULE Sdc2Update ----------------------------
\* The SDC2 board across moves, updates and power cuts (docs/adr/0011, lib/core/src/slot_guard.*,
\* src/hal/esp32/app_main.cpp, src/hal/esp32/lan_update.cpp, src/net/screen_api.cpp).
\* The question: which documented procedure can leave a device that no network action and no power cycle brings back?
\* Run (in this folder): java -cp tla2tools.jar tlc2.TLC -noGenerateSpecTE -config <A..F>.cfg Sdc2Update.tla   (2026-12-22, 3-85 states)
\* Re-run 2026-12-25 (3-159 states): same six results. The one modelled file whose code changed since,
\* screen_api.cpp, changed how a picture upload ends and feeds the watchdog: no slot, otadata or volume step.
\*   A old README ("through the seller once more"), kit ccb18c5, volume stock, no stray cuts   violated
\*   B new README (3e6bce4: the seller step only while fs is stock), same device               holds
\*   C new README, kit ccb18c5, volume shared, power cuts and crashes at any time              violated
\*   D new README, both slots kit 35faf9f (after the first own update), shared, any cuts       holds
\*   E new README, kit 35faf9f in app1, seller still in app0, shared, any cuts                 violated
\*   F as E, but a kit that keeps the volume at LittleFS disk version 2.0, volume stock at first holds
\*
\* Device facts (2026-12-21/22), taken as given, not derived:
\*   - two app slots; otadata names the boot slot; the bootloader never rolls back (otadata UNDEFINED)
\*   - seller boot: power-on + untouched volume -> on Wi-Fi (3/3); soft restart -> off Wi-Fi until a power cycle
\*     (2/2); volume touched by kit (files written, or formatted) -> never on Wi-Fi, every boot (2 devices).
\*     Why: the seller pins LittleFS disk version 2.0 (cfg.disk_version = 0x20000) and a kit up to 35faf9f raised the
\*     volume to 2.1 with its first write; the seller's mount then fails (-22) and its setup returns before Wi-Fi.
\*     The seller never changes otadata on its own.
\*   - seller /update_ota writes the slot it does not run and soft-restarts into it
\*   - kit firmware boots fine after either kind of reset
EXTENDS Naturals

CONSTANTS
  Readme,   \* "old": go through the seller once more, any time (and POST /api/stock); "new": only while fs is stock
  Cuts,     \* TRUE: power cuts and crashes may come at any moment (normal life), not only as procedure steps
  Fw0,      \* kit image in app1 at the start: "old" = ccb18c5 (POST /api/stock, no own /update), "new" = 35faf9f
  Slot0,    \* app0 at the start: "seller" or "new" (after the first own /update overwrote it)
  Pin,      \* TRUE: the "new" kit writes the volume at disk version 2.0 (CONFIG_LITTLEFS_DISK_VERSION_2_0)
  Vol0      \* the seller's LittleFS volume at the start: "stock" (untouched) or "shared" (kit wrote to it)

VARIABLES
  slot,     \* slot[i]: "seller" | "old" | "new"
  boot,     \* otadata: the slot the next boot starts
  on,       \* the chip runs
  run,      \* the slot that runs (meaningful while on)
  guard,    \* kit SlotGuard: "none" | "Trial" | "Kept" | "Updated" | "Stock" (ccb18c5 POST /api/stock?restart=0)
  net,      \* the seller firmware: "none" | "ok" | "stuck" (off Wi-Fi, power cycle helps) | "dead"
  vol,      \* "stock" | "shared20" (kit files, still 2.0) | "shared" (raised to 2.1); never back without a serial cable
  cause     \* how the chip last went down: "power" | "soft"

vars == <<slot, boot, on, run, guard, net, vol, cause>>
Other(i) == 1 - i
Seller == on /\ slot[run] = "seller"
Kit    == on /\ slot[run] # "seller"

Init == /\ slot = [i \in 0..1 |-> IF i = 0 THEN Slot0 ELSE Fw0]
        /\ boot = 1 /\ on = FALSE /\ run = 1 /\ guard = "none" /\ net = "none" /\ vol = Vol0 /\ cause = "power"

\* The bootloader starts what otadata names. Kit: SlotGuard::boot points otadata at the other slot first thing.
Boot == /\ ~on /\ on' = TRUE /\ run' = boot
        /\ IF slot[boot] = "seller"
             THEN /\ net' = IF vol = "shared" THEN "dead" ELSE IF cause = "soft" THEN "stuck" ELSE "ok"
                  /\ UNCHANGED <<slot, boot, guard, vol, cause>>
             ELSE /\ guard' = "Trial" /\ boot' = Other(boot) /\ net' = "none"
                  /\ UNCHANGED <<slot, vol, cause>>

Down(c) == /\ on' = FALSE /\ cause' = c /\ guard' = "none" /\ net' = "none"

\* Unplugging. Without Cuts only where a procedure says so: on the seller, after kept/updated/restart=0, and the
\* deliberate cut within 3 minutes on ccb18c5 that starts the seller (new README: only while fs is stock).
PowerCut == /\ on
            /\ \/ Cuts \/ Seller \/ guard \in {"Kept", "Updated", "Stock"}
               \/ (Kit /\ guard = "Trial" /\ slot[run] = "old" /\ slot[Other(run)] = "seller"
                   /\ (Readme = "old" \/ vol = "stock"))
            /\ Down("power") /\ UNCHANGED <<slot, boot, run, vol>>

\* Panic, watchdog: a soft reset.
Crash == Cuts /\ Kit /\ Down("soft") /\ UNCHANGED <<slot, boot, run, vol>>

\* SlotGuard::step: Wi-Fi, clock and web fine for kConfirmS (180 s) -> otadata back at us.
Confirm == /\ Kit /\ guard = "Trial" /\ boot' = run /\ guard' = "Kept"
           /\ UNCHANGED <<slot, on, run, net, vol, cause>>

\* A save after GET /api/stock/fs: the first kit file on the seller's volume (both kit versions).
Write == /\ Kit /\ vol \in {"stock", "shared20"}
         /\ vol' = IF Pin /\ slot[run] = "new" THEN "shared20" ELSE "shared"
         /\ UNCHANGED <<slot, boot, on, run, guard, net, cause>>

\* ccb18c5 POST /api/stock: otadata -> the seller slot, then ESP.restart() or (restart=0) wait for a power cycle.
ToStock == /\ Readme = "old" /\ Kit /\ slot[run] = "old" /\ slot[Other(run)] = "seller"
           /\ guard \in {"Trial", "Kept"} /\ boot' = Other(run)
           /\ \/ Down("soft") /\ UNCHANGED <<slot, run, vol>>
              \/ guard' = "Stock" /\ UNCHANGED <<slot, on, run, net, vol, cause>>

\* 35faf9f POST /update: writes the slot it does not run, SlotGuard::handOver, ESP.restart().
Update == /\ Kit /\ slot[run] = "new" /\ guard \in {"Trial", "Kept"}
          /\ slot' = [slot EXCEPT ![Other(run)] = "new"] /\ boot' = Other(run)
          /\ Down("soft") /\ UNCHANGED <<run, vol>>

\* The seller's /update_ota with the new SDC2_smalltv.bin.
SellerUpload == /\ Seller /\ net = "ok"
                /\ slot' = [slot EXCEPT ![Other(run)] = "new"] /\ boot' = Other(run)
                /\ Down("soft") /\ UNCHANGED <<run, vol>>

Next == Boot \/ PowerCut \/ Crash \/ Confirm \/ Write \/ ToStock \/ Update \/ SellerUpload
Spec == Init /\ [][Next]_vars

\* Dead: the next or current image is the seller's and the volume is touched. The seller never moves otadata and
\* every boot of it is dead, so no network action or power cycle leaves this (DeadStays checks that).
Dead == /\ vol = "shared" /\ slot[boot] = "seller"
        /\ (~on \/ slot[run] = "seller")
NotDead == ~Dead
DeadStays == [](Dead => []Dead)
=============================================================================
