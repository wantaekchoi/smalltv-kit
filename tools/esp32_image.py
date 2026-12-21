# PlatformIO post script for ESP32 boards with two app slots and no bootloader rollback (docs/adr/0011). After firmware.bin:
#   - the sdkconfig in force has no bootloader app rollback (else esp_ota_set_boot_partition writes the other slot
#     NEW, and a rollback bootloader would abort an image that never confirms itself: the seller firmware)
#   - firmware.bin starts 0xE9 and names chip id custom_chip_id (12 = ESP32-C2)
#   - its size is within board.h kBinMax and within the app slot of the board's partitions.csv
#   - no atomic instruction (amo*.w, lr.w, sc.w): the ESP32-C2 is RV32IMC and stops on one (tools/esp32_isa.py)
#   - a copy named <custom_stock_prefix>smalltv.bin next to it: the seller's page takes only that prefix (the one
#     install through the seller firmware; after it our own POST /update takes firmware.bin)
# Any failure deletes firmware.bin and the copy and fails the build.
import os, re, subprocess, sys
Import("env")  # noqa: F821

kit = env.GetProjectOption("custom_kit_dir")  # noqa: F821
board = env.GetProjectOption("custom_board")  # noqa: F821
prefix = env.GetProjectOption("custom_stock_prefix")  # noqa: F821
chip = int(env.GetProjectOption("custom_chip_id"))  # noqa: F821
bdir = os.path.join(kit, "boards", board)


def fail(build, msg):
    for n in ("firmware.bin", prefix + "smalltv.bin"):
        p = os.path.join(build, n)
        if os.path.exists(p):
            os.remove(p)
    sys.stderr.write("esp32_image.py: FAIL: %s\n" % msg)
    env.Exit(1)  # noqa: F821


def slot_size():
    best = 0
    for line in open(os.path.join(bdir, "partitions.csv")):
        f = [c.strip() for c in line.split("#")[0].split(",")]
        if len(f) >= 5 and f[1] == "app":
            best = max(best, int(f[4], 0))
    return best


def bin_max():
    m = re.search(r"^\s*static constexpr uint32_t kBinMax\s*=\s*(0x[0-9A-Fa-f]+|[0-9]+)\s*;", open(os.path.join(bdir, "board.h")).read(), re.M)
    return int(m.group(1), 0) if m else 0


def check(target, source, env):
    build = env.subst("$BUILD_DIR")
    binp, elf = os.path.join(build, "firmware.bin"), os.path.join(build, "firmware.elf")
    cfg = os.path.join(env.subst("$PROJECT_DIR"), "sdkconfig." + env.subst("$PIOENV"))
    text = open(cfg).read() if os.path.exists(cfg) else ""
    if not text:
        fail(build, "no %s to check" % cfg)
    if re.search(r"^CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y", text, re.M):
        fail(build, "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y in %s" % cfg)
    # A 2.1 write to the seller's volume leaves the seller unable to mount it, so off Wi-Fi for good (ADR-0011).
    if not re.search(r"^CONFIG_LITTLEFS_DISK_VERSION_2_0=y", text, re.M):
        fail(build, "CONFIG_LITTLEFS_DISK_VERSION_2_0=y missing in %s" % cfg)
    data = open(binp, "rb").read()
    if len(data) < 24 or data[0] != 0xE9 or int.from_bytes(data[12:14], "little") != chip:
        fail(build, "firmware.bin is not an ESP image for chip id %d" % chip)
    cap, slot = bin_max(), slot_size()
    if not cap or not slot:
        fail(build, "cannot read kBinMax from board.h or an app slot from partitions.csv in %s" % bdir)
    dis = subprocess.run([env.subst("$CC").replace("gcc", "objdump"), "-d", elf], capture_output=True, text=True).stdout
    if not dis:
        fail(build, "objdump gave nothing")
    amo = re.findall(r"\s(amo[a-z]+\.w|lr\.w|sc\.w)(?:\.(?:aq|rl|aqrl))?\s", dis)   # objdump writes amoadd.w.aqrl
    if amo:
        fail(build, "%d atomic instructions (%s): the C2 has no A extension (tools/esp32_isa.py)" % (len(amo), amo[0]))
    print("esp32_image.py: bin=%d/%d (kBinMax) slot=%d free=%d; rollback off; chip %d; no atomics"
          % (len(data), cap, slot, cap - len(data), chip))
    if len(data) > cap or len(data) > slot:
        fail(build, "firmware.bin %d B is over kBinMax %d or the slot %d" % (len(data), cap, slot))
    out = os.path.join(build, prefix + "smalltv.bin")
    with open(out, "wb") as f:
        f.write(data)
    print("esp32_image.py: upload %s" % out)


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", check)  # noqa: F821
