# uv run --with opencv-python-headless==4.12.0.88 python test/test_wifi_qr.py
# Builds the setup screen header for dummy passwords, draws it with qrRender (lib/core) into a 240x240
# RGB565 framebuffer, saves that as PNG and decodes it with OpenCV's QR detector: the string must be
# exactly the WIFI: payload. Also: escape rules, Nayuki's published "Hello, world!" vector, and setup_pass():
# the setup QR uses SETUP_AP_PASS, never RECOVERY_AP_PASS; the recovery QR (recovery_qr.h) is RECOVERY_AP_PASS only.
import os, subprocess, sys, tempfile
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import cv2
import numpy as np
from wifi_qr import build, setup_pass, wifi_escape, write_outputs
from qrcodegen import QrCode

assert wifi_escape('a;b,c:d\\e"f') == 'a\\;b\\,c\\:d\\\\e\\"f'
assert wifi_escape("plain-pass") == "plain-pass"
qr = QrCode.encode_text("Hello, world!", QrCode.Ecc.LOW)
assert qr.get_size() == 21 and qr.get_mask() == 2, (qr.get_size(), qr.get_mask())

MAIN = r'''
#include <stdio.h>
#include "qr_render.h"
#include QR_HDR
#define CAT(a, b) a##b
#define X(p, s) CAT(p, s)
static uint16_t buf[kScreenW * kScreenH];
int main() {
  qrRender(X(QR, _BITS), X(QR, _W), X(QR, _H), Rect{0, 0, kScreenW, kScreenH}, buf);
  fwrite(buf, 1, sizeof buf, stdout);
}
'''
CASES = (("ci-dummy-pass", "WIFI:T:WPA;S:SmallTV-Setup;P:ci-dummy-pass;;"),
         ("pa;ss,wo:rd!", "WIFI:T:WPA;S:SmallTV-Setup;P:pa\\;ss\\,wo\\:rd!;;"))
with tempfile.TemporaryDirectory() as d:
    with open(os.path.join(d, "main.cpp"), "w") as f:
        f.write(MAIN)

    def decode(pw):
        write_outputs(pw, d)
        return decode_dir(d)

    def decode_dir(bd, hdr="wifi_qr.h", prefix="WIFI_QR"):
        exe, png = os.path.join(d, "draw"), os.path.join(d, "screen.png")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-DQR_HDR=\"%s\"" % hdr, "-DQR=" + prefix, "-I", bd, "-I", os.path.join(ROOT, "lib/core/src"),
                        os.path.join(d, "main.cpp"), os.path.join(ROOT, "lib/core/src/qr_render.cpp"), "-o", exe], check=True)
        fb = np.frombuffer(subprocess.run([exe], check=True, capture_output=True).stdout, "<u2").reshape(240, 240)
        cv2.imwrite(png, np.where(fb == 0xFFFF, 255, 0).astype(np.uint8))
        got, _, _ = cv2.QRCodeDetector().detectAndDecode(cv2.imread(png, cv2.IMREAD_GRAYSCALE))
        print("decoded", got)
        return got

    for pw, want in CASES:
        got = decode(pw)
        assert got == want, (got, want)

    # The build takes the QR password from SETUP_AP_PASS; the recovery password must not be in it,
    # and a missing or shared setup password stops the build.
    env = os.path.join(d, "secrets.env")
    def secrets(text):
        with open(env, "w") as f:
            f.write(text)
        return env
    got = decode(setup_pass(secrets("RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=setup-only-22\n")))
    assert got == "WIFI:T:WPA;S:SmallTV-Setup;P:setup-only-22;;", got
    assert "recovery-only-1" not in got, got
    for bad in ("RECOVERY_AP_PASS=recovery-only-1\n",
                "RECOVERY_AP_PASS=same-pass-123\nSETUP_AP_PASS=same-pass-123\n",
                "RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=short\n",
                "RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=change-me-setup\n",
                "RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=change-me-8chars\n",
                "RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=ci-dummy-pass\n"):
        try:
            setup_pass(secrets(bad))
        except ValueError:
            continue
        raise AssertionError("accepted: " + bad)
    assert setup_pass(secrets("RECOVERY_AP_PASS=r-1234567\nSETUP_AP_PASS=ci-dummy-setup\n"), allow_dummy=True) == "ci-dummy-setup"

    # build() is the SCons block's body: setup_secret.h and the setup QR must carry SETUP_AP_PASS only,
    # the recovery QR RECOVERY_AP_PASS only (docs/adr/0004-recovery-screen-qr.md).
    secrets("RECOVERY_AP_PASS=recovery-only-1\nSETUP_AP_PASS=setup-only-22\n")
    bd = os.path.join(d, "out")
    build(d, bd)
    hdr = open(os.path.join(bd, "setup_secret.h")).read()
    assert '"setup-only-22"' in hdr and "recovery-only-1" not in hdr, "setup_secret.h"
    assert decode_dir(bd) == "WIFI:T:WPA;S:SmallTV-Setup;P:setup-only-22;;"
    assert decode_dir(bd, "recovery_qr.h", "RECOVERY_QR") == "WIFI:T:WPA;S:SmallTV-Recovery;P:recovery-only-1;;"
    # longest allowed recovery password, every escaped character: still fits and decodes
    long_pw = "r;,:" + "x" * 59
    write_outputs(long_pw, bd, "recovery")
    assert decode_dir(bd, "recovery_qr.h", "RECOVERY_QR") == "WIFI:T:WPA;S:SmallTV-Recovery;P:r\\;\\,\\:%s;;" % ("x" * 59)
    for bad in ("SETUP_AP_PASS=setup-only-22\n", "RECOVERY_AP_PASS=short\nSETUP_AP_PASS=setup-only-22\n"):
        secrets(bad)
        try:
            build(d, bd)
        except ValueError:
            continue
        raise AssertionError("build accepted: " + bad)
print("wifi_qr ok")
