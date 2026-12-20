# pre: script of the ESP32-C2 env (platformio.ini). -march/-mabi in build_flags reach the compilers
# only; the link (which multilib of libstdc++/libc/libgcc) and the assembler need them as well, before PlatformIO
# copies the environment for the libraries (so pre:, not post:). The C2 is RV32IMC: no atomic instructions.
Import("env")  # noqa: F821
ISA = ["-march=rv32imc_zicsr_zifencei", "-mabi=ilp32"]
env.Append(LINKFLAGS=ISA, ASFLAGS=ISA)  # noqa: F821
