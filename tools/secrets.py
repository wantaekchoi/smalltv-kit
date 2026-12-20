# PlatformIO extra script: injects RECOVERY_AP_PASS from secrets.env. It makes no .gz:
# the upload is the raw firmware.bin only (recovery rejects gzip, ADR-0004).
# Error messages never echo the password.
import hashlib, os, re, sys
Import("env")  # noqa: F821

DUMMY = ("change-me-8chars", "ci-dummy-pass")
ALLOWED = re.compile(r"^[A-Za-z0-9!#%&()*+,./:;<=>?@^_{|}~-]{8,63}$")

def fail(msg):
    sys.stderr.write("secrets.py: %s\n" % msg)
    env.Exit(1)  # noqa: F821

path = os.path.join(env["PROJECT_DIR"], "secrets.env")  # noqa: F821
if not os.path.isfile(path):
    fail("secrets.env is missing (copy secrets.env.example and set RECOVERY_AP_PASS)")
pw = None
with open(path, encoding="utf-8") as f:
    for line in f:
        line = line.rstrip("\r\n")
        if line.startswith("RECOVERY_AP_PASS="):
            pw = line.split("=", 1)[1]
if pw is None or not ALLOWED.match(pw):
    fail("RECOVERY_AP_PASS must be 8..63 characters from A-Za-z0-9 and !#%&()*+,./:;<=>?@^_{|}~-")
# The password goes through a generated header, not -D: the allowed set contains shell
# metacharacters that would break the compiler command line. "?" is escaped so a
# trigraph-looking password cannot trip -Wtrigraphs.
hdr_dir = env.subst("$BUILD_DIR")  # noqa: F821
os.makedirs(hdr_dir, exist_ok=True)
hdr = os.path.join(hdr_dir, "recovery_secret.h")
text = '#pragma once\n#define RECOVERY_AP_PASS "%s"\n' % pw.replace("?", "\\?")
if not os.path.isfile(hdr) or open(hdr, encoding="utf-8").read() != text:
    with open(hdr, "w", encoding="utf-8") as f:
        f.write(text)
env.Append(CCFLAGS=["-include", hdr])  # noqa: F821
defs = []
fp = hashlib.sha256(("smalltv:" + pw).encode()).hexdigest()[:8]
defs.append(("RECOVERY_PASS_FP", env.StringifyMacro(fp)))  # noqa: F821
if pw in DUMMY:
    if os.environ.get("ALLOW_DUMMY_PASS") != "1":
        fail("RECOVERY_AP_PASS is an example value; set a real one (or ALLOW_DUMMY_PASS=1 for CI builds)")
    defs.append(("RECOVERY_PASS_DUMMY", 1))
env.Append(CPPDEFINES=defs)  # noqa: F821
