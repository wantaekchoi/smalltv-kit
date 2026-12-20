#pragma once
#include <stdint.h>

// The cap on an HTTP answer's body (one tile buffer holds it), apart from http_get.h so code without libc (the wasm
// build of weather_parse) can name it.
static constexpr uint32_t kHttpBodyMax = 2048;
