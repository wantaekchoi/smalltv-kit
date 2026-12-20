#pragma once
#include <stddef.h>
// JSON string body escape into out (always 0-terminated). Returns false if it did not fit.
bool jsonEsc(char* out, size_t cap, const char* in);
