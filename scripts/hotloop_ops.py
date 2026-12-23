#!/usr/bin/env python3
"""Software-op call sites in the animated faces' code, from the linked image (docs/reference/face-budget.ko.md 기계어 확인).

For every function a face's objects define (features/<face>/*.cpp.o), disassembles it from firmware.elf and counts
the calls to the soft div/mod/mul/float helpers and to pgm_read_*_unaligned (flash reads that go through a call), plus
`mull` (the 32 x 32 multiply instruction), split into inside a loop (between a backward branch and its target) and
outside. A helper in ROM or IRAM is out of call0 range, so the call is `l32r aN, <literal>; callx0 aN`: the literal's
word is read from the ELF to name the target. Static call sites, not how often they run.

  python3 scripts/hotloop_ops.py [--env <env>] [--faces birds,sand,ridges] [--all] [--loops-only]

--env defaults to the first env in platformio.ini that names a board (as the Makefile's ENVS).
"""
import argparse, os, re, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TC = os.path.expanduser("~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-")
HELPERS = {  # column: helper symbols
    "udiv": ["__udivsi3"], "sdiv": ["__divsi3"], "umod": ["__umodsi3"], "smod": ["__modsi3"],
    "div64": ["__udivdi3", "__divdi3", "__umoddi3", "__moddi3"], "mul64": ["__muldi3", "__umulsidi3", "__mulsidi3"],
    "float": ["__addsf3", "__subsf3", "__mulsf3", "__divsf3", "__floatsisf", "__fixsfsi", "__adddf3", "__muldf3", "__divdf3"],
    "flash": ["pgm_read_dword_unaligned", "pgm_read_word_unaligned", "pgm_read_dword_with_offset"],
}
COLS = list(HELPERS) + ["mull"]
ANIMATED = ["birds", "sand", "ridges", "aurora", "fire", "fish", "jelly", "lenia"]
BRANCH = re.compile(r"^(b[a-z]+(\.n)?|j)$")


def elf_reader(path):
    """vaddr -> bytes for the image's loaded sections, and its symbols (file, name, value, size, type, bind)."""
    data = open(path, "rb").read()
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, _ = struct.unpack_from("<HHH", data, 0x2E)
    secs = [struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize) for i in range(shnum)]
    loaded = [(s[3], s[4], s[5]) for s in secs if s[1] == 1 and s[3]]  # PROGBITS with an address: addr, off, size

    def word(addr):
        for a, off, size in loaded:
            if a <= addr < a + size - 3:
                return struct.unpack_from("<I", data, off + addr - a)[0]
        return None

    syms = []
    for s in secs:
        if s[1] != 2:  # SYMTAB
            continue
        strtab = secs[s[6]]
        cur = None
        for i in range(s[5] // 16):
            nm, val, size, info, _, _ = struct.unpack_from("<IIIBBH", data, s[4] + i * 16)
            name = data[strtab[4] + nm:data.index(b"\0", strtab[4] + nm)].decode()
            typ, bind = info & 15, info >> 4
            if typ == 4:
                cur = name
            syms.append((cur if bind == 0 else None, name, val, size, typ, bind))
    return word, syms


def defined_funcs(obj):
    out = subprocess.run([TC + "nm", "--defined-only", "-S", obj], capture_output=True, text=True, check=True).stdout
    funcs = []
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "TtWw":
            funcs.append((p[3], int(p[1], 16), p[2] in "tw" and p[2] == "t"))
    return funcs


def demangle(names):
    out = subprocess.run([TC + "c++filt"], input="\n".join(n.replace("$", ".") for n in names), capture_output=True, text=True).stdout.splitlines()
    return dict(zip(names, out))


def count(elf, word, addr2name, start, size):
    dis = subprocess.run([TC + "objdump", "-d", "--start-address=%#x" % start, "--stop-address=%#x" % (start + size), elf],
                         capture_output=True, text=True, check=True).stdout
    ins, loops, reg = [], [], {}
    for line in dis.splitlines():
        m = re.match(r"^\s*([0-9a-f]+):\s+[0-9a-f]+\s+(\S+)\s*(.*)$", line)
        if not m:
            continue
        a, op, args = int(m.group(1), 16), m.group(2), m.group(3)
        target = None
        if op == "l32r":
            r, lit = re.match(r"(a\d+), ([0-9a-f]+)", args).groups()
            reg[r] = word(int(lit, 16))
        elif op in ("callx0", "callx8"):
            target = addr2name.get(reg.get(args.strip()))
        elif op == "call0":
            target = addr2name.get(int(args.split()[0], 16))
        elif BRANCH.match(op):
            t = int(re.findall(r"([0-9a-f]{8})", args)[-1], 16)
            if start <= t < a:
                loops.append((t, a))
        ins.append((a, op, target))
    res = {c: [0, 0] for c in COLS}
    other = {}  # other functions called inside a loop: name -> sites
    for a, op, target in ins:
        inloop = any(lo <= a <= hi for lo, hi in loops)
        col = "mull" if op == "mull" else next((c for c, h in HELPERS.items() if target in h), None)
        if col:
            res[col][0 if inloop else 1] += 1
        elif target and inloop:
            other[target] = other.get(target, 0) + 1
    return res, len(loops), other


def first_board_env():
    env = None
    for line in open(os.path.join(ROOT, "platformio.ini")):
        if line.startswith("[env:"):
            env = line.strip()[5:-1]
        elif env and re.match(r"custom_board\s*=", line):
            return env


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--env", default=first_board_env())
    ap.add_argument("--faces", default="birds,sand,ridges")
    ap.add_argument("--all", action="store_true", help="every animated face")
    ap.add_argument("--loops-only", action="store_true", help="only functions with a helper call inside a loop")
    a = ap.parse_args()
    build = os.path.join(ROOT, ".pio", "build", a.env)
    elf = os.path.join(build, "firmware.elf")
    word, syms = elf_reader(elf)
    addr2name = {}
    for f, name, val, size, typ, bind in syms:
        if name and typ in (0, 2):
            addr2name.setdefault(val, name)
    faces = ANIMATED if a.all else a.faces.split(",")
    print("| 페이스 | 함수 | 바이트 | 루프 | " + " | ".join(COLS) + " | 루프 안 다른 호출 |")
    print("|---|---|---|---|" + "---|" * (len(COLS) + 1))
    for face in faces:
        objdir = os.path.join(build, "features", face)
        rows = []
        for o in sorted(os.listdir(objdir)):
            if not o.endswith(".o"):
                continue
            src = o[:-2]
            for name, size, local in defined_funcs(os.path.join(objdir, o)):
                hits = [s for s in syms if s[1] == name and s[4] == 2 and (s[0] == src if local else s[5] != 0)]
                if local and len(hits) > 1:
                    hits = [s for s in hits if s[3] == size] or hits
                if not hits:
                    continue  # inlined everywhere or dropped by --gc-sections
                _, _, val, fsize, _, _ = hits[0]
                res, nloops, other = count(elf, word, addr2name, val & ~1, fsize)
                if (any(v[0] for v in res.values()) if a.loops_only else any(sum(v) for v in res.values()) or other):
                    rows.append((name, fsize, nloops, res, other))
        names = demangle(sorted({r[0] for r in rows} | {k for r in rows for k in r[4]}))
        for name, fsize, nloops, res, other in sorted(rows, key=lambda r: -r[1]):
            cells = " | ".join("%d/%d" % tuple(res[c]) if sum(res[c]) else "·" for c in COLS)
            calls = ", ".join("%s×%d" % (short(names[k]), v) for k, v in sorted(other.items(), key=lambda kv: -kv[1]))
            print("| %s | `%s` | %d | %d | %s | %s |" % (face, short(names[name]), fsize, nloops, cells, calls or "·"))
    print("\n칸: 루프 안/밖 호출 자리 수(정적). 루프 = 뒤로 가는 분기 수. mull 은 명령, 나머지는 호출.")


def short(n):
    n = n.replace("(anonymous namespace)::", "")
    n = re.sub(r"\(.*?\)::\{lambda\(.*", "::{lambda}", n)
    return re.sub(r"^(GenHead\* genSim)<.*", r"\1", re.sub(r"\((?!lambda).*", "", n))


if __name__ == "__main__":
    sys.exit(main())
