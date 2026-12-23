#!/usr/bin/env python3
"""Face load measurement on the device, and its analysis (docs/reference/face-budget.ko.md 「기기에서 재기」). stdlib only.

  run      python3 scripts/measure_faces.py run --ip <device IP> --faces birds,sand,ridges --runs 3 --secs 60
           For each face and run: POST /api/measure?face=<face>, warm up, poll GET /api/diag?frames=1 every --poll s,
           raw replies to measure-<date>/<ip>.jsonl in the current directory (or --out); POST ?face=off at the end.
  analyze  python3 scripts/measure_faces.py analyze <dir|jsonl> [--vs <dir|jsonl>] [--train jelly,fish,...]
  --selftest  synthetic data: the bootstrap and the fit must recover the values they were made from, and the parser
           must read test/data/measure_frames.json (the firmware's exact reply format, src/net/diag_api.cpp).
"""
import argparse, datetime, json, os, random, statistics, sys, time, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIELDS = ("step", "draw", "push", "px", "bands", "rects", "dt")
RING = 20          # lib/core/src/frame_ring.h kFrameRingN
FASTEST_FPS = 13.5  # 불 80 ms tick (12.5/s) plus the clock's second
# Poll so the ring cannot fill between polls even if a reply is late: it holds RING / FASTEST_FPS = 1.48 s.
POLL_S = round(RING / FASTEST_FPS / 3, 2)   # 0.49 s
BUSY_WINDOW_MS = 10000                      # normal.cpp busyTick


# ---- device ----
def http(ip, path, post=False, timeout=5):
    req = urllib.request.Request("http://%s%s" % (ip, path), method="POST" if post else "GET",
                                 headers={"X-SmallTV": "1", "Host": ip} if post else {})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read().decode()


def run(a):
    out_dir = a.out or "measure-" + datetime.date.today().isoformat()
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, a.ip + ".jsonl")
    inv = datetime.datetime.now().isoformat(timespec="seconds")   # this invocation: runs of an earlier one in the same file stay apart
    with open(path, "a") as log:
        try:
            for face in a.faces.split(","):
                for r in range(a.runs):
                    print("%s run %d: %s" % (face, r, http(a.ip, "/api/measure?face=" + face, post=True)), flush=True)
                    time.sleep(a.warm)
                    end, first, seen, lost = time.time() + a.secs, True, None, 0
                    while time.time() < end:
                        t = time.time()
                        try:
                            body = http(a.ip, "/api/diag?frames=1" + ("&ops=1" if first else ""))
                        except OSError as e:
                            log.write(json.dumps({"inv": inv, "t": t, "face": face, "run": r, "error": str(e)}) + "\n")
                            time.sleep(a.poll)
                            continue
                        first = False
                        log.write(json.dumps({"inv": inv, "t": t, "face": face, "run": r, "reply": body}) + "\n")
                        rep = parse_reply(body)
                        if seen is not None and rep["frames"] and rep["frames"][-1][0] < seen:
                            print("  seq went back (reboot or ring cleared): counting from here", flush=True)
                            seen = None
                        if seen is not None and rep["frames"] and rep["frames"][0][0] > seen + 1:
                            lost += rep["frames"][0][0] - seen - 1
                        if rep["frames"]:
                            seen = rep["frames"][-1][0]
                        time.sleep(max(0.0, a.poll - (time.time() - t)))
                    print("  frames lost between polls: %d" % lost, flush=True)
        finally:
            print("off:", http(a.ip, "/api/measure?face=off", post=True))
    print("wrote", path)


# ---- parsing ----
def parse_reply(body):
    """The /api/diag?frames=1 reply; frames as (number, dict), number = seq - n + k (diag_api.cpp handleFrames)."""
    d = json.loads(body)
    n, unit = len(d["frames"]), d["cy_unit"]
    frames = []
    for k, f in enumerate(d["frames"]):
        e = dict(zip(FIELDS, f))
        for c in ("step", "draw", "push"):
            e[c + "_sat"] = e[c] == 0xFFFF
            e[c] *= unit
        frames.append((d["seq"] - n + k, e))
    return {"measure": d["measure"], "hz": d["cpu_mhz"] * 1e6, "up_ms": d["up_ms"], "busy": d["busy_pct"], "seq_raw": d["seq"],
            "frames": frames, "ops": d.get("ops")}


def load(paths, skip_frames=3):
    """face -> {"frames": [...], "busy": [...], "hz": .., "ops": ..}: frames deduped by number within a stretch (one
    invocation's run, cut where seq or up_ms goes back: a reboot, or the ring cleared for a new face); one busy value per
    10 s window, taken as the first reply in each window-long stretch of up_ms; the first frames of a stretch (face
    entry, a full redraw) dropped."""
    data = {}
    files = []
    for p in paths:
        files += [os.path.join(p, f) for f in sorted(os.listdir(p)) if f.endswith(".jsonl")] if os.path.isdir(p) else [p]
    for fp in files:
        runs, stretches = {}, []
        for line in open(fp):
            rec = json.loads(line)
            if "reply" in rec:
                runs.setdefault((rec.get("inv", ""), rec["face"], rec["run"]), []).append(parse_reply(rec["reply"]))
        for (_, face, _), reps in runs.items():
            cur = []
            for x in reps:
                if cur and (x["seq_raw"] < cur[-1]["seq_raw"] or x["up_ms"] < cur[-1]["up_ms"]):
                    stretches.append((face, cur))
                    cur = []
                cur.append(x)
            stretches.append((face, cur))
        for face, reps in stretches:
            reps = [x for x in reps if x["measure"] == face]
            if not reps:
                continue
            f = data.setdefault(face, {"frames": [], "busy": [], "hz": reps[0]["hz"], "ops": None})
            f["ops"] = f["ops"] or next((x["ops"] for x in reps if x["ops"]), None)
            got = {}
            for x in reps:
                for num, e in x["frames"]:
                    got[num] = e
            nums = sorted(got)[skip_frames:]
            f["frames"] += [got[k] for k in nums]
            next_ms = reps[0]["up_ms"] + BUSY_WINDOW_MS   # the window in force at the run's start may hold another face
            for x in reps:
                if x["up_ms"] >= next_ms:
                    f["busy"].append(x["busy"])
                    next_ms = x["up_ms"] + BUSY_WINDOW_MS
    return data


# ---- statistics ----
def quartiles(xs):
    q = statistics.quantiles(xs, n=4) if len(xs) > 1 else [xs[0]] * 3
    return q[0], statistics.median(xs), q[2]


def boot_diff(a, b, n=2000, seed=1, block=1):
    """95 % CI of median(b) - median(a), percentile bootstrap. block > 1: moving blocks of that many consecutive
    values (frames follow each other; iid resampling would make the interval too narrow)."""
    rnd = random.Random(seed)

    def resample(xs):
        if block <= 1:
            return [xs[rnd.randrange(len(xs))] for _ in xs]
        out = []
        while len(out) < len(xs):
            i = rnd.randrange(max(1, len(xs) - block + 1))
            out += xs[i:i + block]
        return out[:len(xs)]

    ds = sorted(statistics.median(resample(b)) - statistics.median(resample(a)) for _ in range(n))
    return statistics.median(b) - statistics.median(a), ds[int(0.025 * n)], ds[int(0.975 * n) - 1]


def lstsq2(x1, x2, y):
    """y ~ c1 x1 + c2 x2, least squares (normal equations). ValueError when x1 and x2 are (nearly) proportional: a
    full-frame face pushes 57,600 px in 15 bands every frame, so full-frame faces alone cannot part px from bands. The
    bound: 1 - cos^2 of the two columns is 2e-5 for full frames with the clock's rect once a minute, 2e-2 and up once a
    dirty-rect face (birds, sand) is in."""
    s11, s12, s22 = sum(a * a for a in x1), sum(a * b for a, b in zip(x1, x2)), sum(b * b for b in x2)
    s1y, s2y = sum(a * c for a, c in zip(x1, y)), sum(b * c for b, c in zip(x2, y))
    det = s11 * s22 - s12 * s12
    if det <= 1e-3 * s11 * s22:
        raise ValueError("px and bands are proportional in the training frames: add a dirty-rect face to --train")
    return (s1y * s22 - s2y * s12) / det, (s2y * s11 - s1y * s12) / det


def face_rate(f):
    """Per second: compute cycles, px, bands (means over the recorded frames x frames per second)."""
    fr = f["frames"]
    fps = 1000.0 * len(fr) / sum(e["dt"] for e in fr)
    mean = lambda k: sum(e[k] for e in fr) / len(fr)
    return fps, (mean("step") + mean("draw")) * fps, mean("px") * fps, mean("bands") * fps


def fit(data, train):
    """busy % = base + 100 (step + draw + push_px px + window bands) fps / hz. push_px and window: per-frame push cycles
    on px and bands over the training faces' frames; base: the training faces' busy left over, averaged."""
    fr = [e for k in train for e in data[k]["frames"]]
    push_px, window = lstsq2([e["px"] for e in fr], [e["bands"] for e in fr], [e["push"] for e in fr])
    rest = [statistics.median(data[k]["busy"]) - model(data[k], 0, push_px, window) for k in train if data[k]["busy"]]
    return statistics.mean(rest), push_px, window


def model(f, base, push_px, window):
    fps, comp, px, bands = face_rate(f)
    return base + 100.0 * (comp + push_px * px + window * bands) / f["hz"]


def drop_empty(data):
    for k in [k for k in data if not data[k]["frames"]]:
        print("%s: no frames recorded (backlight 0, or every reply in its warm-up), left out" % k)
        del data[k]
    return data


def analyze(a):
    data = drop_empty(load(a.paths))
    faces = sorted(data)
    full = [k for k in faces if statistics.median(e["px"] for e in data[k]["frames"]) > 50000]
    train = a.train.split(",") if a.train else full
    held = [k for k in faces if k not in train]
    if len(train) >= 2:
        try:
            base, pp, win = fit(data, train)
            print("fit on %s: base %.1f %%, push %.1f cycles/px, window %.0f cycles/band" % (",".join(train), base, pp, win))
            for k in held:
                print("  held out %s: predicted %.1f, measured %s" % (k, model(data[k], base, pp, win), med(data[k]["busy"])))
        except ValueError as e:
            print("fit on %s: %s" % (",".join(train), e))
    lofo = {}
    for k in faces:
        others = [o for o in faces if o != k and data[o]["busy"]]
        if len(others) >= 2:
            try:
                lofo[k] = model(data[k], *fit(data, others))
            except ValueError:
                pass
    print("\n| 페이스 | 계산 사이클 | SPI 사이클 | 예측 busy | 실측 busy 중앙값 [IQR] | 전류 |")
    print("|---|---|---|---|---|---|")
    for k in faces:
        fr, busy = data[k]["frames"], data[k]["busy"]
        comp = statistics.median(e["step"] + e["draw"] for e in fr)
        push = statistics.median(e["push"] for e in fr)
        q = quartiles(busy) if busy else None
        pred = "%.1f" % lofo[k] if k in lofo else "—"
        meas = "%g [%g–%g]" % (q[1], q[0], q[2]) if q else "—"
        err = " (%+.1f)" % (lofo[k] - q[1]) if q and k in lofo else ""
        print("| %s | %s | %s | %s%s | %s | 미검증 |" % (k, "{:,.0f}".format(comp), "{:,.0f}".format(push), pred, err, meas))
    print("\n예측 busy: 그 페이스를 뺀 나머지로 맞춘 식(leave-one-face-out), 괄호는 예측 − 실측 %p.")
    print("\n| 페이스 | 프레임 | 중앙값 [IQR]: step | draw | push | px | bands | busy 표본 | 포화 |")
    print("|---|---|---|---|---|---|---|---|---|")
    for k in faces:
        fr = data[k]["frames"]
        cells = []
        for c in ("step", "draw", "push", "px", "bands"):
            lo, m, hi = quartiles([e[c] for e in fr])
            cells.append("{:,.0f} [{:,.0f}–{:,.0f}]".format(m, lo, hi))
        sat = sum(e["step_sat"] or e["draw_sat"] or e["push_sat"] for e in fr)
        print("| %s | %d | %s | %d | %d |" % (k, len(fr), " | ".join(cells), len(data[k]["busy"]), sat))
    ops = next((data[k]["ops"] for k in faces if data[k]["ops"]), None)
    if ops:
        print("\nops (cycles/call):", ", ".join("%s %s" % kv for kv in ops.items()))
    if a.vs:
        other = drop_empty(load(a.vs))
        print("\n| 페이스 | 지표 | 전 | 후 | 차이(후 − 전) [95 % CI] |")
        print("|---|---|---|---|---|")
        for k in faces:
            if k not in other:
                continue
            for name, xs, ys, blk in (("busy", data[k]["busy"], other[k]["busy"], 1),
                                       ("frame cycles", total(data[k]), total(other[k]), a.block)):
                if len(xs) > 1 and len(ys) > 1:
                    d, lo, hi = boot_diff(xs, ys, n=a.resamples, block=blk)
                    print("| %s | %s | %s | %s | %+.4g [%+.4g, %+.4g] |" % (k, name, med(xs), med(ys), d, lo, hi))


def total(f):
    return [e["step"] + e["draw"] + e["push"] for e in f["frames"]]


def med(xs):
    return "%g" % statistics.median(xs) if xs else "—"


# ---- self test ----
def selftest():
    rnd = random.Random(7)
    # bootstrap: medians 100 and 112, the CI holds 12 and not 0
    a = [rnd.gauss(100, 5) for _ in range(300)]
    b = [rnd.gauss(112, 5) for _ in range(300)]
    d, lo, hi = boot_diff(a, b, n=2000)
    assert lo < 12 < hi and lo > 0, (d, lo, hi)
    d, lo, hi = boot_diff(a, a[::-1], n=2000, block=20)
    assert lo <= 0 <= hi, (d, lo, hi)
    # fit: push = 110 cycles/px + 1,600 cycles/band, base 4 %, recovered from frames and busy made with them
    hz, data = 160e6, {}
    for face, px, bands, comp, dt in (("a", 55200, 15, 5e6, 100), ("b", 13942, 9.8, 2e6, 100), ("c", 55200, 15, 9e6, 200),
                                      ("d", 9333, 6.2, 3e6, 100), ("e", 53760, 15, 8e6, 150)):
        fr = []
        for _ in range(400):
            p, n = int(px * rnd.uniform(0.8, 1.2)), max(1, round(bands * rnd.uniform(0.7, 1.3)))
            fr.append({"step": comp * 0.3, "draw": comp * 0.7, "push": 110 * p + 1600 * n + rnd.gauss(0, 2000),
                       "px": p, "bands": n, "dt": dt, "step_sat": False, "draw_sat": False, "push_sat": False})
        f = {"frames": fr, "hz": hz, "ops": None, "busy": []}
        f["busy"] = [model(f, 4.0, 110, 1600) + rnd.gauss(0, 0.5) for _ in range(12)]
        data[face] = f
    base, pp, win = fit(data, ["a", "b", "c"])
    try:   # full frames only (57,600 px in 15 bands each): px and bands cannot be told apart
        lstsq2([57600] * 50, [15] * 50, [7e6] * 50)
        assert False, "a collinear fit must refuse"
    except ValueError:
        pass
    try:   # the same, with the clock's rect on one frame a minute (600 frames): still nothing to part them by
        lstsq2([57600] * 599 + [58800], [15] * 599 + [17], [7e6] * 599 + [7.1e6])
        assert False, "a nearly collinear fit must refuse"
    except ValueError:
        pass
    assert abs(pp - 110) < 1 and abs(win - 1600) < 300 and abs(base - 4) < 0.5, (base, pp, win)
    for k in ("d", "e"):
        assert abs(model(data[k], base, pp, win) - statistics.median(data[k]["busy"])) < 1.0, k
    # parser: the fixture is the firmware's format (diag_api.cpp handleFrames + addOps)
    rep = parse_reply(open(os.path.join(ROOT, "test", "data", "measure_frames.json")).read())
    assert rep["measure"] == "birds" and rep["hz"] == 160e6 and rep["busy"] == 45
    assert [n for n, _ in rep["frames"]] == list(range(1214, 1234)), [n for n, _ in rep["frames"]]
    first = rep["frames"][0][1]
    assert first["step"] == 2780 * 256 and first["px"] == 9600 and first["bands"] == 6 and first["dt"] == 100
    assert rep["frames"][-1][1]["draw_sat"] and rep["ops"]["udiv"] == 61
    # load: the same (invocation, face, run) across a reboot (seq and up_ms restart) keep both sets
    # of frames, numbers 0..9 twice, none merged; a face with no frames is left out, not a crash
    import tempfile
    def reply(face, seq, up, frames):
        return json.dumps({"measure": face, "cpu_mhz": 160, "up_ms": up, "busy_pct": 40, "seq": seq, "cy_unit": 256,
                           "frames": [[1, 2, 3, px, 1, 1, 100] for px in frames]}, separators=(",", ":"))
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "x.jsonl"), "w") as f:
            for inv, base in (("a", 100), ("a", 200)):   # one invocation: only seq going back splits them
                for seq in (5, 10):
                    f.write(json.dumps({"inv": inv, "face": "sand", "run": 0,
                                        "reply": reply("sand", seq, 90000 - base * 100 + seq * 100, range(base + seq - 5, base + seq))}) + "\n")
                f.write(json.dumps({"inv": inv, "face": "jelly", "run": 0, "reply": reply("jelly", 0, 5000, [])}) + "\n")
        got = drop_empty(load([d], skip_frames=0))
    assert sorted(e["px"] for e in got["sand"]["frames"]) == list(range(100, 110)) + list(range(200, 210)), got["sand"]
    assert "jelly" not in got
    print("selftest: OK")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--selftest", action="store_true")
    sub = ap.add_subparsers(dest="cmd")
    r = sub.add_parser("run")
    r.add_argument("--ip", required=True)
    r.add_argument("--faces", required=True, help="kFaces names, comma separated (/api/diag face)")
    r.add_argument("--runs", type=int, default=3)
    r.add_argument("--secs", type=float, default=60, help="seconds polled per run; 6 busy windows at 60")
    r.add_argument("--warm", type=float, default=12, help="seconds after switching before polling")
    r.add_argument("--poll", type=float, default=POLL_S)
    r.add_argument("--out")
    z = sub.add_parser("analyze")
    z.add_argument("paths", nargs="+")
    z.add_argument("--vs", nargs="+", help="a second dataset (after): bootstrap CI of the median difference")
    z.add_argument("--train", help="faces to fit on; default the full-frame ones (median px > 50,000)")
    z.add_argument("--resamples", type=int, default=2000)
    z.add_argument("--block", type=int, default=20, help="bootstrap block length for per-frame values")
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if a.cmd == "run":
        return run(a)
    if a.cmd == "analyze":
        return analyze(a)
    ap.print_help()


if __name__ == "__main__":
    sys.exit(main())
