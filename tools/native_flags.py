# PlatformIO extra script for [env:native]: C++-only strict flags go to CXXFLAGS so the
# C file Unity generates (unity_config.c) is not built with -fno-rtti -Werror (gcc rejects that).
Import("env")  # noqa: F821
env.Append(CXXFLAGS=["-std=c++17", "-Wall", "-Wextra", "-Werror", "-fno-exceptions", "-fno-rtti"])  # noqa: F821

# A changed header alone did not rebuild the tests that include it: they passed on the old code (2026-12-22; a device
# build recompiles everything). So when a header, or a device file a test includes (test/support/device), is newer than
# the last run, the objects go and all is compiled again.
import os  # noqa: E402
from pathlib import Path  # noqa: E402
build, root = Path(env.subst("$BUILD_DIR")), Path(env.subst("$PROJECT_SRC_DIR")).parent  # noqa: F821
stamp = build / "headers.stamp"
newest = max((h.stat().st_mtime for d in ("lib", "features", "src", "test", "boards") for h in (root / d).rglob("*")
              if h.suffix == ".h" or (h.suffix == ".cpp" and d in ("features", "src"))), default=0)
if not stamp.exists() or stamp.stat().st_mtime < newest:
    for o in [*build.rglob("*.o"), *build.rglob("*.a")]:
        o.unlink()
    build.mkdir(parents=True, exist_ok=True)
    stamp.touch()
    os.utime(stamp, (newest, newest))
