#!/usr/bin/env python3
"""Screen studio on the Mac (ADR-0012): serves studio/ on 127.0.0.1 and forwards PUT /api/screen, and nothing
else, to the device. usage: studio/serve.py HOST [--port 8240]   (HOST = the device's IP, as for curl)"""
import argparse
import http.server
import json
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STUDIO = ROOT / "studio"
WASM = STUDIO / "renderer.wasm"
TIMEOUT = 4  # seconds per connect/read: a device that is off or a wrong address gives 502 within 5 s
BODY_MAX = 4096  # twice the device's 2048; anything larger is refused unread


def make_server(host, port):
    class Handler(http.server.SimpleHTTPRequestHandler):
        timeout = 5  # a client that sends less body than it announced is dropped instead of holding a thread

        def __init__(self, *a, **k):
            super().__init__(*a, directory=str(STUDIO), **k)

        def parse_request(self):
            # DNS rebinding: a page on another name that resolves to 127.0.0.1 must not reach the device through us.
            if not super().parse_request():
                return False
            port = self.server.server_address[1]
            ok = {f"127.0.0.1:{port}", f"localhost:{port}"}
            if port == 80:  # browsers leave the default port out of Host
                ok |= {"127.0.0.1", "localhost"}
            if self.headers.get("Host") in ok:
                return True
            self.close_connection = True
            self.reply(403, b'{"error":"host"}')
            return False

        def end_headers(self):
            self.send_header("Cache-Control", "no-store")  # a rebuilt renderer.wasm/app.js must never be served stale
            super().end_headers()

        def reply(self, status, body, ctype="application/json"):
            self.send_response(status)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_PUT(self):
            if self.path != "/api/screen":
                return self.send_error(404)
            n = self.headers.get("Content-Length", "")
            if not (n.isascii() and n.isdigit()):  # missing, not a number or negative
                return self.reply(400, b'{"error":"length"}')
            if int(n) > BODY_MAX:
                self.close_connection = True  # the body is left unread
                return self.reply(413, b'{"error":"too_big"}')
            body = self.rfile.read(int(n))
            req = urllib.request.Request(f"http://{host}/api/screen", data=body, method="PUT",
                                         headers={"X-SmallTV": "1", "Content-Type": "application/json"})
            try:
                with urllib.request.urlopen(req, timeout=TIMEOUT) as r:
                    self.reply(r.status, r.read(), r.headers.get("Content-Type", "application/json"))
            except urllib.error.HTTPError as e:  # the device's 4xx/5xx, passed on as is
                with e:
                    self.reply(e.code, e.read(), e.headers.get("Content-Type", "application/json"))
            except OSError as e:  # refused, unreachable, timed out
                self.reply(502, json.dumps({"error": "device", "detail": str(e)}).encode())

        def do_POST(self):
            self.send_error(405)

        do_DELETE = do_PATCH = do_POST

    return http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)


def build_wasm_if_stale():
    srcs = [*(ROOT / "lib/core/src").iterdir(), STUDIO / "wasm_api.cpp", STUDIO / "frame.h",
            ROOT / "scripts/build_wasm.sh"]
    if not WASM.exists() or WASM.stat().st_mtime < max(p.stat().st_mtime for p in srcs):
        if not shutil.which("zig"):
            sys.exit("studio: zig is needed to build renderer.wasm and was not found on PATH")
        subprocess.run([str(ROOT / "scripts/build_wasm.sh")], check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("host", help="device address, e.g. its IP")
    ap.add_argument("--port", type=int, default=8240)
    args = ap.parse_args()
    build_wasm_if_stale()
    srv = make_server(args.host, args.port)
    print(f"studio: http://127.0.0.1:{args.port}/  (uploads go to http://{args.host}/api/screen)")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    sys.exit(main())
