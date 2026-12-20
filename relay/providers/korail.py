"""Korail's passenger train run records (data.go.kr 15125762, an example region adapter): per station and day every
train that stops there, with times; it holds days up to yesterday, so the estimate is last week's same weekday, and
today's run plan says which of those trains run today. A train that passes drawn stations without stopping is put
between the stops it does make: drawn stops, or anchors off the drawn track at a guessed distance past the station
they hang from (the source's "anchors" setting). Train numbers give the grade (the API has none).
  records(raw, place) -> [{no, m, via, arr, dep}]   estimates(recs, t, runs, names, metres, route) -> [model.OnLine]"""
import json, re
from datetime import date

import model

GRADES = {1: "KTX", 2: "ITX", 3: "MU"}


def grade(no):
    """Grade from the train number (Korail's numbering, an assumption): under 1000 KTX, 1000-1199 ITX-새마을 and
    새마을, 1200-1999 무궁화, 2000-2999 ITX-마음; 0 = not drawn."""
    if not no or no <= 0:
        return 0
    return 1 if no < 1000 else 2 if no < 1200 else 3 if no < 2000 else 2 if no < 3000 else 0


def sec_of_run(s, ymd):
    """"2026-11-28 08:26:00.0" as seconds from the start of run day ymd ("20261128"), past 86,400 after midnight."""
    m = re.search(r"(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2}):(\d{2})", str(s or ""))
    y = re.fullmatch(r"(\d{4})(\d{2})(\d{2})", str(ymd or ""))
    if not m or not y:
        return None
    days = (date(int(m[1]), int(m[2]), int(m[3])) - date(int(y[1]), int(y[2]), int(y[3]))).days
    return days * 86400 + int(m[4]) * 3600 + int(m[5]) * 60 + int(m[6])


def items(raw):
    """(result ok, [items], totalCount) of one answer page."""
    try:
        doc = json.loads(raw) if isinstance(raw, (bytes, str)) else raw
        code = doc["response"]["header"]["resultCode"]
        body = doc["response"].get("body") or {}
    except (ValueError, KeyError, TypeError):
        return False, [], 0
    it = (body.get("items") or {}).get("item", []) if isinstance(body.get("items"), dict) else []
    it = it if isinstance(it, list) else [it]
    try:
        ok = code not in (None, "") and int(code) == 0
    except ValueError:
        ok = False
    return ok, it, int(body.get("totalCount") or 0)


def placer(names, metres, anchors, aliases=None):
    """name -> (m, via): a drawn stop (via None) or an anchor (via: the metres of the stop it hangs from). aliases:
    {the API's name: the drawn stop's}."""
    at = {n: (metres[i], None) for i, n in enumerate(names)}
    for alias, real in (aliases or {}).items():
        if real in at:
            at.setdefault(alias, at[real])
    for name, a in (anchors or {}).items():
        if a.get("via") in at:
            base = at[a["via"]][0]
            at.setdefault(name, (base + a["m"], base))
    return at


def records(raw, place):
    out = []
    for it in items(raw)[1]:
        at = place.get(str(it.get("stn_nm") or "").strip())
        try:
            no = int(it.get("trn_no"))
        except (TypeError, ValueError):
            continue
        if at is None or not grade(no):
            continue
        arr, dep = sec_of_run(it.get("trn_arvl_dt"), it.get("run_ymd")), sec_of_run(it.get("trn_dptre_dt"), it.get("run_ymd"))
        arr = dep if arr is None else arr   # 시발: no arrival
        dep = arr if dep is None else dep   # 종착: no departure
        if arr is None:
            continue
        out.append({"no": no, "m": at[0], "via": at[1], "arr": arr, "dep": dep})
    return out


def plan_runs(ok, nos):
    """Today's plan as a filter, or None (no filter) unless it came whole and every number is one."""
    return sorted(set(nos)) if ok and nos and all(isinstance(n, int) and n > 0 for n in nos) else None


def on_track(m, down, metres):
    for i in range(len(metres) - 1):
        m0, m1 = metres[i], metres[i + 1]
        if m0 <= m <= m1:
            f = (m - m0) / (m1 - m0)
            return (i, i + 1, f, m1 - m) if down else (i + 1, i, 1 - f, m - m0)
    return None


def estimates(recs, t, runs, names, metres, route):
    """Trains the timetable puts on the drawn track at second-of-run-day t, flagged estimated."""
    by = {}
    for r in recs:
        if runs is not None and r["no"] not in runs:
            continue
        lst = by.setdefault(r["no"], [])
        if not any(x["m"] == r["m"] for x in lst):
            lst.append(r)
    out = []
    for no, rs in by.items():
        rs.sort(key=lambda x: x["arr"])
        head = GRADES[grade(no)]
        for j, r in enumerate(rs):
            n = rs[j + 1] if j + 1 < len(rs) else None
            if r["arr"] <= t < r["dep"]:
                if r["m"] in metres:
                    i = metres.index(r["m"])
                    out.append(model.OnLine(route, names[i], names[i], 255, 0, model.FLAG_EST, head, no))
                break
            if n and r["dep"] <= t < n["arr"] and n["m"] != r["m"]:
                down = n["m"] > r["m"]
                v = abs(n["m"] - r["m"]) / (n["arr"] - r["dep"])
                m = r["m"] + (n["m"] - r["m"]) * (t - r["dep"]) / (n["arr"] - r["dep"])
                via = r["via"] if r["via"] is not None else n["via"]
                at = None if via is not None and m > via else on_track(m, down, metres)
                if at:
                    out.append(model.OnLine(route, names[at[0]], names[at[1]], max(0, min(255, round(at[2] * 255))),
                                            max(0, min(1800, round(at[3] / v))), model.FLAG_EST, head, no))
                break
    return out
