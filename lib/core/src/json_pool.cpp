// The only translation unit with the jsmn implementation; the header sees declarations only.
#define JSMN_STRICT
#include "jsmn.h"
#include "json_pool.h"

static jsmntok_t g_tok[kJsonTok];

jsmntok_t* jsonPool() { return g_tok; }

int jsonParse(const char* js, uint32_t n) {
  jsmn_parser ps;
  jsmn_init(&ps);
  return jsmn_parse(&ps, js, n, g_tok, kJsonTok);
}

bool jsonIsStr(const char* js, const jsmntok_t* t, int i, const char* s) {
  const jsmntok_t& k = t[i];
  if (k.type != JSMN_STRING) return false;
  int n = k.end - k.start;
  for (int j = 0; j < n; j++) if (s[j] == 0 || s[j] != js[k.start + j]) return false;
  return s[n] == 0;
}

namespace {
// Text extent of a token: jsmn string tokens exclude their quotes.
int lo(const jsmntok_t& k) { return k.type == JSMN_STRING ? k.start - 1 : k.start; }
int hi(const jsmntok_t& k) { return k.type == JSMN_STRING ? k.end + 1 : k.end; }

// js[a, b) is JSON blanks around exactly one sep (sep 0: blanks only).
bool gapOk(const char* js, int a, int b, char sep) {
  bool got = sep == 0;
  for (int p = a; p < b; p++) {
    char ch = js[p];
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') continue;
    if (ch != sep || got) return false;
    got = true;
  }
  return got;
}

}  // namespace

bool jsonStructOk(const char* js, const jsmntok_t* t, int r) {
  for (int i = 0; i < r; i++) {
    const jsmntok_t& o = t[i];
    if (o.type == JSMN_PRIMITIVE) {   // number characters or a word; jsmn takes "1:2" as one primitive
      for (int p = o.start; p < o.end; p++) {
        char ch = js[p];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || ch == '-' || ch == '+' || ch == '.' || ch == 'E')) return false;
      }
    }
    if (o.type != JSMN_OBJECT && o.type != JSMN_ARRAY) continue;
    bool obj = o.type == JSMN_OBJECT;
    int pos = o.start + 1, k = 0, j = i + 1;
    while (j < r && t[j].start < o.end) {
      char sep = k == 0 ? 0 : (obj && (k & 1)) ? ':' : ',';
      if (!gapOk(js, pos, lo(t[j]), sep)) return false;
      if (obj && !(k & 1) && (t[j].type != JSMN_STRING || t[j].size != 1)) return false;
      pos = hi(t[j]);
      for (j++; j < r && t[j].start < pos; j++) {}   // skip the child's subtree
      k++;
    }
    if (!gapOk(js, pos, o.end - 1, 0) || k != (obj ? 2 * o.size : o.size)) return false;
  }
  return true;
}

