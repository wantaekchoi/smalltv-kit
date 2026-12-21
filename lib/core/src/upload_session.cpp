#include "upload_session.h"

void upReset(UpSession& s) { s = UpSession{}; }

static void reject(UpSession& s, UpErr e) { s.st = UpSt::Rejected; s.err = e; }

void upStart(UpSession& s, bool headerOk, ManErr e, const Manifest& m, bool (*imageOk)(const uint8_t*, uint32_t)) {
  if (s.st != UpSt::Idle) return;
  if (!headerOk) return reject(s, UpErr::Header);
  if (e != ManErr::Ok) { s.man = e; return reject(s, UpErr::Manifest); }
  s.st = UpSt::Writing;
  s.seq = m.seq;
  s.size = m.size;
  s.got = 0;
  s.hdrOk = imageOk;
  for (int i = 0; i < 32; i++) s.sha[i] = m.sha256[i];
}

int32_t upChunk(UpSession& s, const uint8_t* b, uint32_t n) {
  if (s.st != UpSt::Writing) return -1;
  if (n == 0) return 0;   // the server's last WRITE call can be empty
  if (s.got == 0 && !s.hdrOk(b, n)) { reject(s, UpErr::Image); return -1; }
  if (n > s.size - s.got) { reject(s, UpErr::Size); return -1; }
  s.got += n;
  if (s.got < s.size) return (int32_t)n;
  s.held = b[n - 1];
  return (int32_t)(n - 1);
}

bool upEnd(UpSession& s, const uint8_t digest[32]) {
  if (s.st != UpSt::Writing) return false;
  if (s.got != s.size) { reject(s, UpErr::Size); return false; }
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= (uint8_t)(digest[i] ^ s.sha[i]);
  if (diff) { reject(s, UpErr::Hash); return false; }
  return true;
}

void upCommitted(UpSession& s) {
  if (s.st == UpSt::Writing) { s.st = UpSt::Done; s.err = UpErr::Ok; }
}

void upFail(UpSession& s, UpErr e) {
  if (s.st == UpSt::Idle || s.st == UpSt::Writing) reject(s, e);
}

const char* upErrName(const UpSession& s) {
  switch (s.err) {
    case UpErr::None: return "none";
    case UpErr::Ok: return "ok";
    case UpErr::Header: return "header";
    case UpErr::Manifest: return manErrName(s.man);
    case UpErr::NoFile: return "no_file";
    case UpErr::Image: return "image";
    case UpErr::Size: return "size";
    case UpErr::Hash: return "hash";
    case UpErr::Flash: return "flash";
    case UpErr::Aborted: return "aborted";
    case UpErr::Host: return "host";
  }
  return "?";
}

int upHttpCode(const UpSession& s) {
  switch (s.err) {
    case UpErr::Ok: return 200;
    case UpErr::Header:
    case UpErr::Host: return 403;
    case UpErr::Manifest: return s.man == ManErr::Seq ? 403 : 400;
    case UpErr::Flash: return 500;
    default: return 400;
  }
}
