#pragma once
#include "render.h"

// Sunrise and sunset at the device place: the theme's auto (render.h uiThemeLight) and the faces whose sky follows
// the time share this one function.
// The place in micro-degrees (Settings.latE6, lonE6; normal.cpp sets it every frame); both 0 = none.
void sunPlace(int32_t latE6, int32_t lonE6);
// Local sunrise and sunset, minutes after midnight, for the frame's date and the place (zone offset from hh:mm vs
// nowUtc); 06:00 and 18:00 with no place. Approximate: within about 10 minutes below 60 degrees latitude (no equation
// of time, no refraction).
// Rise may be below 0 and set past 1440 (a zone far from its longitude): compare with these, modulo a day.
void sunTimes(const Frame& f, int16_t* rise, int16_t* set);
// m (minutes after midnight) moved by whole days into from .. from + 1439.
int32_t sunWrap(int32_t m, int32_t from);
// The sun is up at minute m: rise <= m < set, modulo a day.
bool sunUp(int32_t m, int16_t rise, int16_t set);
