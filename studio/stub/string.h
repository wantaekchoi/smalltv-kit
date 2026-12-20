#pragma once
// wasm32-freestanding has no libc: the four calls lib/core makes, defined in studio/wasm_api.cpp.
// Only scripts/build_wasm.sh puts this directory on the include path.
extern "C" {
void* memset(void* d, int c, __SIZE_TYPE__ n);
void* memcpy(void* d, const void* s, __SIZE_TYPE__ n);
void* memmove(void* d, const void* s, __SIZE_TYPE__ n);
int memcmp(const void* a, const void* b, __SIZE_TYPE__ n);
}
