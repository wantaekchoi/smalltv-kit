#pragma once
// GPIO0 and GPIO2 are boot-strap pins: they must be HIGH at every reset for a normal
// flash boot. Set them as the very first thing, and again in the crash callback.
// GPIO15 is never touched. No flash access here.
void bootPinsHigh();
