# PlatformIO extra script for [env:native]: C++-only strict flags go to CXXFLAGS so the
# C file Unity generates (unity_config.c) is not built with -fno-rtti -Werror (gcc rejects that).
Import("env")  # noqa: F821
env.Append(CXXFLAGS=["-std=c++17", "-Wall", "-Wextra", "-Werror", "-fno-exceptions", "-fno-rtti"])  # noqa: F821
