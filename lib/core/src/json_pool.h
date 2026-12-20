#pragma once
#include <stdint.h>

// One jsmn token array for every JSON reader in the loop (plan T3 Ruling 4): the screen file and
// a feature's HTTP answer. They never run at the same time and never call each other.
// ponytail: static, not stack (3.5 KB would eat the ESP8266 stack); not reentrant.
#define JSMN_HEADER
#include "jsmn.h"

static constexpr int kJsonTok = 224;
jsmntok_t* jsonPool();
// jsmn (strict) over js[0, n) into jsonPool(): token count, or a JSMN_ERROR_* value.
int jsonParse(const char* js, uint32_t n);
// jsmn strict still takes {"k"}, [,] and missing commas. True when every container's separators,
// key types and child count are right, so a reader may assume key, value, key, value.
bool jsonStructOk(const char* js, const jsmntok_t* t, int r);
// Token i is the string s.
bool jsonIsStr(const char* js, const jsmntok_t* t, int i, const char* s);
