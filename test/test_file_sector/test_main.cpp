#include <string.h>
#include <unity.h>
#include "file_sector.h"
#include "settings.h"

void setUp() {}
void tearDown() {}

// In-memory files; a power cut drops the next write or rename.
struct FakeFiles : FileOps {
  struct F { char name[16]; uint8_t data[256]; int len; } f[4] = {};
  bool cutWrite = false, cutRename = false, mounted = true;
  F* find(const char* p) { for (auto& x : f) if (x.len >= 0 && x.name[0] && !strcmp(x.name, p)) return &x; return nullptr; }
  F* slot(const char* p) { if (F* x = find(p)) return x; for (auto& x : f) if (!x.name[0]) { strcpy(x.name, p); return &x; } return nullptr; }
  int read(const char* p, uint32_t off, uint8_t* buf, uint32_t n) override {
    if (!mounted) return -2;
    F* x = find(p); if (!x) return -1;
    int k = 0; for (uint32_t i = off; i < (uint32_t)x->len && (uint32_t)k < n; i++) buf[k++] = x->data[i];
    return k;
  }
  bool write(const char* p, const uint8_t* buf, uint32_t n) override {
    if (!mounted) return false;
    F* x = slot(p); if (!x || n > sizeof x->data) return false;
    if (cutWrite) { cutWrite = false; x->len = (int)n / 2; memcpy(x->data, buf, n / 2); return false; }  // half a file
    memcpy(x->data, buf, n); x->len = (int)n; return true;
  }
  bool rename(const char* from, const char* to) override {
    if (!mounted) return false;
    if (cutRename) { cutRename = false; return false; }
    F* a = find(from); if (!a) return false;
    if (F* b = find(to)) { b->name[0] = 0; }
    strcpy(a->name, to); return true;
  }
  bool remove(const char* p) override { if (!mounted) return false; if (F* x = find(p)) x->name[0] = 0; return true; }
};

static Settings mk(const char* city) { Settings s; settingsDefaults(&s); strncpy(s.city, city, sizeof(s.city) - 1); return s; }

void absent_files_load_defaults() {
  FakeFiles fs; FileSector a(fs, "/set.a", "/set.tmp"), b(fs, "/set.b", "/set.tmp");
  SettingsStore st(a, b); Settings s;
  TEST_ASSERT_FALSE(st.load(&s)); TEST_ASSERT_EQUAL_STRING("KST-9", s.tz);
}
void roundtrip_through_files() {
  FakeFiles fs; FileSector a(fs, "/set.a", "/set.tmp"), b(fs, "/set.b", "/set.tmp");
  SettingsStore st(a, b); TEST_ASSERT_TRUE(st.save(mk("One"))); TEST_ASSERT_TRUE(st.save(mk("Two")));
  SettingsStore st2(a, b); Settings s; TEST_ASSERT_TRUE(st2.load(&s));
  TEST_ASSERT_EQUAL_STRING("Two", s.city); TEST_ASSERT_EQUAL_UINT32(2, st2.seq());
  TEST_ASSERT_NULL(fs.find("/set.tmp"));
}
void cut_during_write_keeps_old() {
  FakeFiles fs; FileSector a(fs, "/set.a", "/set.tmp"), b(fs, "/set.b", "/set.tmp");
  SettingsStore st(a, b); st.save(mk("Old"));
  fs.cutWrite = true; TEST_ASSERT_FALSE(st.save(mk("New")));
  SettingsStore st2(a, b); Settings s; TEST_ASSERT_TRUE(st2.load(&s)); TEST_ASSERT_EQUAL_STRING("Old", s.city);
  fs.cutRename = true; TEST_ASSERT_FALSE(st2.save(mk("New")));
  SettingsStore st3(a, b); TEST_ASSERT_TRUE(st3.load(&s)); TEST_ASSERT_EQUAL_STRING("Old", s.city);
  TEST_ASSERT_TRUE(st3.save(mk("New")));   // a stale tmp does not block the next save
  SettingsStore st4(a, b); TEST_ASSERT_TRUE(st4.load(&s)); TEST_ASSERT_EQUAL_STRING("New", s.city);
}
void corrupt_file_loads_defaults() {
  FakeFiles fs; FileSector a(fs, "/set.a", "/set.tmp"), b(fs, "/set.b", "/set.tmp");
  SettingsStore st(a, b); st.save(mk("X"));
  fs.find("/set.a")->data[20] ^= 0x40;
  SettingsStore st2(a, b); Settings s; TEST_ASSERT_FALSE(st2.load(&s)); TEST_ASSERT_EQUAL_STRING("", s.city);
  fs.find("/set.a")->len = 7;   // truncated
  TEST_ASSERT_FALSE(st2.load(&s));
}
void unmounted_fs_defaults_and_save_fails() {
  FakeFiles fs; fs.mounted = false; FileSector a(fs, "/set.a", "/set.tmp"), b(fs, "/set.b", "/set.tmp");
  SettingsStore st(a, b); Settings s;
  TEST_ASSERT_FALSE(st.load(&s)); TEST_ASSERT_EQUAL_STRING("KST-9", s.tz);
  TEST_ASSERT_FALSE(st.save(mk("Y")));
}
void only_whole_record_writes() {
  FakeFiles fs; FileSector a(fs, "/set.a", "/set.tmp"); uint32_t w = 0;
  TEST_ASSERT_FALSE(a.write(1, &w, 1));   // not at word 0: unsupported
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(absent_files_load_defaults);
  RUN_TEST(roundtrip_through_files);
  RUN_TEST(cut_during_write_keeps_old);
  RUN_TEST(corrupt_file_loads_defaults);
  RUN_TEST(unmounted_fs_defaults_and_save_fails);
  RUN_TEST(only_whole_record_writes);
  return UNITY_END();
}
