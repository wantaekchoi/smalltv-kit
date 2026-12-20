# README grid pictures in docs/images/ (grid-*), all from this repository's code, none from a device: the simulator
# (tools/readme_shots.cpp) for the faces and the aircraft takeover, test/test_transit's frames for the transit views (the
# made-up area pack and bundles in contract/fixtures/), and the settings page (src/net/web_page.cpp) in headless Chrome
# against a fake /api/state.
#   uv run --with pillow==13.0.0 tools/readme_shots.py [--chrome PATH]
# Needs a host C++ compiler, pio (the transit frames), node, Chrome. No position is used: the forecast has 0, 0, the
# aircraft has no map, the settings page shows Seoul City Hall.
import argparse, http.server, json, os, re, subprocess, sys, tempfile, threading
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "docs", "images")
# (name, screen file, seconds after entry, theme of the tour): a moment when each background is under way.
FACES = [("weather", "features/weather/face.json", 20, ""), ("clock", "docs/screens/clock.json", 20, ""),
         ("fish", "features/fish/face.json", 20, ""), ("birds", "features/birds/face.json", 20, ".light"),
         ("sand", "features/sand/face.json", 85, ""), ("ridges", "features/ridges/face.json", 20, ""),
         ("aurora", "features/aurora/face.json", 20, ""), ("jelly", "features/jelly/face.json", 60, ""),
         ("fire", "features/fire/face.json", 90, ""), ("lenia", "features/lenia/face.json", 60, "")]
STATE = {"bri": 160, "night_bri": 40, "night_from": 23, "night_to": 7, "tz": "KST-9", "lat": 37566500, "lon": 126978000,
         "rotate_min": 5, "h12": 0, "theme": 0, "rotate_faces": ""}
SHOT_H = 1500


def run(*a, **k):
    subprocess.run(a, cwd=ROOT, check=True, **k)


def frames(path):
    b = open(path, "rb").read()
    n = 240 * 240 * 2
    out = []
    for i in range(0, len(b), n):
        im = Image.new("RGB", (240, 240))
        px = memoryview(b[i:i + n]).cast("H")
        im.putdata([((p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3) for p in px])
        out.append(im)
    return out


def png(im, name, size=240):
    if size != 240:
        im = im.resize((size, size), Image.LANCZOS)
    im.quantize(colors=64, method=Image.MEDIANCUT, dither=Image.NONE).save(os.path.join(OUT, name), optimize=True)


def page_html():
    # What sendPage(kSettingsPage) sends: kPageHead (UI_PAGE_VARS and the CSS) and the page with the face macros put in,
    # as test/page/settings_page.test.mjs builds it.
    gen = json.loads(subprocess.run([sys.executable, "tools/features.py", "page"], cwd=ROOT, check=True, capture_output=True, text=True).stdout)
    src = open(os.path.join(ROOT, "src/net/web_page.cpp"), encoding="utf-8").read()
    src = re.sub(r'\)HTML"((?: \w+)+) R"HTML\(', lambda m: "".join(gen[n] for n in m.group(1).split()), src)
    vars_ = re.search(r'#define UI_PAGE_VARS "(.*)"', open(os.path.join(ROOT, "lib/core/src/ui_tokens.h"), encoding="utf-8").read()).group(1)
    css = re.search(r'R"CSS\((.*?)\)CSS"', src, re.S).group(1)
    page = re.search(r'kSettingsPage\[\] PROGMEM =\s*R"HTML\((.*?)\)HTML"', src, re.S).group(1)
    return ("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><style>"
            + vars_ + css + page).encode()


def settings_shot(chrome, tmp):
    html = page_html()
    answers = {"/api/state": STATE, "/api/screen": open(os.path.join(ROOT, FACES[0][1]), "rb").read().strip(), "/api/diag": {"fl_map": "none"}}

    class H(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            p = self.path.split("?")[0]
            body, ct = (html, "text/html; charset=utf-8") if p == "/" else ((lambda v: v if isinstance(v, bytes) else json.dumps(v).encode())(answers.get(p, {})), "application/json")
            self.send_response(200); self.send_header("Content-Type", ct); self.end_headers(); self.wfile.write(body)

        def log_message(self, *a):
            pass

    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    shot = os.path.join(tmp, "settings.png")
    run(chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--window-size=520,%d" % SHOT_H,
        "--virtual-time-budget=3000", "--user-data-dir=" + os.path.join(tmp, "chrome"),
        "--screenshot=" + shot, "http://127.0.0.1:%d/" % srv.server_address[1],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    srv.shutdown()
    Image.open(shot).convert("RGB").quantize(colors=128, dither=Image.NONE).save(os.path.join(OUT, "settings.png"), optimize=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--chrome", default="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        sh = subprocess.run([sys.executable, "tools/features.py", "sh", tmp], cwd=ROOT, check=True, capture_output=True, text=True).stdout
        env = dict(l.split("=", 1) for l in sh.split("\n") if "=" in l)
        inc, src = (env[k].strip("'").split() for k in ("FEAT_INC", "FEAT_SRC"))
        core = ["lib/core/src/%s.cpp" % n for n in ("render", "sun", "asset", "screen_file", "text", "json_pool", "crc32", "settings")]
        exe = os.path.join(tmp, "readme_shots")
        run("c++", "-std=c++17", "-O2", "-fno-exceptions", "-fno-rtti", "-Ilib/core/src", "-Istudio", *inc,
            "tools/readme_shots.cpp", "studio/sim_api.cpp", *core, *src, "-o", exe)
        run(exe, tmp, "test/data/open-meteo-forecast.json", "studio/sim_near.json", *("%s=%s@%d" % (n, f, t * 1000) for n, f, t, _ in FACES))
        # The transit views: test_transit draws the golden bundles on the golden pack in both themes (TRANSIT_PPM).
        run("pio", "test", "-e", "native", "-f", "test_transit", env={**os.environ, "TRANSIT_PPM": tmp}, stdout=subprocess.DEVNULL)
        clips = {n: frames(os.path.join(tmp, n + th + ".rgb565")) for n, _, _, th in FACES}
        clips["flight"] = frames(os.path.join(tmp, "flight.rgb565"))
        clips["transit"] = [Image.open(os.path.join(tmp, "map_dark.ppm")).convert("RGB")]
        clips["board"] = [Image.open(os.path.join(tmp, "board_dark.ppm")).convert("RGB")]
        for n, fr in clips.items():
            png(fr[len(fr) // 2], "face-%s.png" % n, 120)   # docs/reference/features.md
        # The README grid, 240 px each: weather clock, transit map (dark and light), arrival board, aircraft takeover, one
        # animated face (every second frame of the fish clip, so the GIF stays small).
        for n, im in (("weather", clips["weather"][0]), ("map", clips["transit"][0]), ("board", clips["board"][0]),
                      ("flight", clips["flight"][len(clips["flight"]) // 2]),
                      ("map-light", Image.open(os.path.join(tmp, "map_light.ppm")).convert("RGB"))):
            png(im, "grid-%s.png" % n)
        fish = [im.quantize(colors=64, method=Image.MEDIANCUT, dither=Image.NONE) for im in clips["fish"][::2]]
        fish[0].save(os.path.join(OUT, "grid-fish.gif"), save_all=True, append_images=fish[1:], duration=300, loop=0, optimize=True)
        settings_shot(a.chrome, tmp)
    for f in sorted(os.listdir(OUT)):
        print("%8d  docs/images/%s" % (os.path.getsize(os.path.join(OUT, f)), f))


if __name__ == "__main__":
    main()
